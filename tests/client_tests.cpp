#include <QtTest>
#include <cmath>
#include <cstring>
#include <memory>
#include <QCryptographicHash>
#include <QDir>
#include <QHostAddress>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>
#include <QFile>
#include <QJsonObject>
#include "core/app_config.h"
#include "core/audio_calibration.h"
#include "core/beam_frame.h"
#include "core/file_hash.h"
#include "core/fibonacci.h"
#include "core/frame_protocol.h"
#include "core/inference_utils.h"
#include "core/parameter_limits.h"
#include "core/server_release_client.h"
#include "core/waveform_buffer.h"
#include "net/control_client.h"
#include "net/update_client.h"
#include "net/updater_control_client.h"
#include "record/recording_naming.h"
#include "record/scan_csv.h"
#include "record/scan_format.h"
#include "record/scan_reader.h"
#include "record/scan_recording_writer.h"
#include "record/ebf_csv.h"
#include "record/ebf_format.h"
#include "record/ebf_reader.h"

namespace
{
    void PutU16(QByteArray &bytes, int offset, quint16 value)
    {
        bytes[offset] = static_cast<char>(value & 0xFF);
        bytes[offset + 1] = static_cast<char>((value >> 8) & 0xFF);
    }

    void PutU32(QByteArray &bytes, int offset, quint32 value)
    {
        bytes[offset] = static_cast<char>(value & 0xFF);
        bytes[offset + 1] = static_cast<char>((value >> 8) & 0xFF);
        bytes[offset + 2] = static_cast<char>((value >> 16) & 0xFF);
        bytes[offset + 3] = static_cast<char>((value >> 24) & 0xFF);
    }

    void PutU64(QByteArray &bytes, int offset, quint64 value)
    {
        for (int i = 0; i < 8; i++)
            bytes[offset + i] = static_cast<char>((value >> (8 * i)) & 0xFF);
    }

    QByteArray MakeFrame(beamedge::client::MessageType type,
                         quint32 requestId,
                         quint64 sequence,
                         quint64 timestampNs,
                         const QByteArray &payload)
    {
        QByteArray frame(40 + payload.size(), Qt::Uninitialized);
        std::memcpy(frame.data(), "BEAM", 4);
        PutU16(frame, 4, beamedge::client::PROTOCOL_VERSION);
        PutU16(frame, 6, static_cast<quint16>(type));
        PutU32(frame, 8, 0);
        PutU32(frame, 12, static_cast<quint32>(payload.size()));
        PutU32(frame, 16, requestId);
        PutU32(frame, 20, 0);
        PutU64(frame, 24, sequence);
        PutU64(frame, 32, timestampNs);
        std::memcpy(frame.data() + 40, payload.constData(), static_cast<size_t>(payload.size()));
        return frame;
    }

    QByteArray MakeBfPayload(quint32 sampleRateMilliHz, const QVector<qint32> &samples)
    {
        QByteArray payload(32 + samples.size() * 4, '\0');
        PutU32(payload, 0, sampleRateMilliHz);
        PutU32(payload, 4, static_cast<quint32>(samples.size()));
        PutU32(payload, 8, 1);
        for (int i = 0; i < samples.size(); i++)
            PutU32(payload, 32 + i * 4, static_cast<quint32>(samples[i]));
        return payload;
    }

    QByteArray MakeInferencePayload(const QVector<qint32> &values)
    {
        QByteArray payload(32 + values.size() * 4, '\0');
        PutU32(payload, 0, static_cast<quint32>(values.size()));
        PutU32(payload, 4, 1);
        for (int i = 0; i < values.size(); i++)
            PutU32(payload, 32 + i * 4, static_cast<quint32>(values[i]));
        return payload;
    }

    QByteArray MakeScanPayload(quint32 pointsHalf, const QVector<quint16> &values)
    {
        QByteArray payload(32 + values.size() * 2, Qt::Uninitialized);
        PutU32(payload, 0, pointsHalf);
        PutU32(payload, 4, static_cast<quint32>(values.size()));
        PutU32(payload, 8, 10000000);
        PutU32(payload, 12, 15000);
        PutU32(payload, 16, static_cast<quint32>(-30000));
        PutU32(payload, 20, 12000);
        PutU32(payload, 24, 1);
        for (int i = 0; i < values.size(); i++)
            PutU16(payload, 32 + i * 2, values[i]);
        return payload;
    }
}

class ClientCoreTest : public QObject
{
    Q_OBJECT

private slots:
    void controlRequestAndParser()
    {
        const QByteArray frame = beamedge::client::encodeControlRequest(42, QStringLiteral("ack"), QJsonObject());
        QCOMPARE(frame.size(), 40 + QJsonDocument(QJsonObject{{"cmd", "ack"}, {"params", QJsonObject()}}).toJson(QJsonDocument::Compact).size());

        int frame_count = 0;
        quint16 type = 0;
        quint32 request_id = 0;
        QByteArray payload;
        QString parser_error;
        beamedge::client::FrameParser parser(
            [&](const beamedge::client::FrameHeader &header, const QByteArray &data)
            {
                ++frame_count;
                type = static_cast<quint16>(header.type);
                request_id = header.requestId;
                payload = data;
            },
            [&](const QString &error)
            { parser_error = error; });

        parser.append(frame.left(7));
        QCOMPARE(frame_count, 0);
        parser.append(frame.mid(7, 11));
        QCOMPARE(frame_count, 0);
        parser.append(frame.mid(18));
        QCOMPARE(frame_count, 1);
        QCOMPARE(type, static_cast<quint16>(beamedge::client::MessageType::ControlRequest));
        QCOMPARE(request_id, 42u);
        QVERIFY(parser_error.isEmpty());
        const QJsonObject request = QJsonDocument::fromJson(payload).object();
        QCOMPARE(request.value("cmd").toString(), QStringLiteral("ack"));
    }

    void controlResponse()
    {
        const QByteArray json = R"({"ok":true,"cmd":"start","error":0,"info":"","params":{}})";
        const QByteArray frame = MakeFrame(beamedge::client::MessageType::ControlResponse, 17, 0, 0, json);
        beamedge::client::FrameHeader header;
        QString error;
        QVERIFY(beamedge::client::decodeFrameHeader(frame.left(40), &header, &error));
        beamedge::client::ControlResponse response;
        QVERIFY(beamedge::client::parseControlResponse(header, frame.mid(40), &response, &error));
        QCOMPARE(response.requestId, 17u);
        QCOMPARE(response.cmd, QStringLiteral("start"));
        QVERIFY(response.ok);
        QCOMPARE(response.error, 0);
    }

    void extendedFramesAndHash()
    {
        const QByteArray model_payload("model-bytes");
        const QByteArray model_frame = beamedge::client::encodeFrame(
            beamedge::client::MessageType::ModelData, 0, 0, model_payload);
        beamedge::client::FrameHeader header;
        QString error;
        QVERIFY(beamedge::client::decodeFrameHeader(model_frame.left(40), &header, &error));
        QCOMPARE(static_cast<quint16>(header.type),
                 static_cast<quint16>(beamedge::client::MessageType::ModelData));
        QCOMPARE(model_frame.mid(40), model_payload);

        const QJsonObject hello{{"token", "beamedge-update"}, {"size", "12"}, {"sha256", QString(64, 'a')}};
        const QByteArray hello_frame = beamedge::client::encodeJsonFrame(
            beamedge::client::MessageType::UpdateHello, 0, hello);
        QVERIFY(beamedge::client::decodeFrameHeader(hello_frame.left(40), &header, &error));
        QCOMPARE(static_cast<quint16>(header.type),
                 static_cast<quint16>(beamedge::client::MessageType::UpdateHello));
        QCOMPARE(QJsonDocument::fromJson(hello_frame.mid(40)).object(), hello);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("package.bin"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray content(300000, 'x');
        QVERIFY(file.write(content) == content.size());
        file.close();
        QString sha;
        qint64 size = 0;
        error.clear();
        QVERIFY2(beamedge::client::computeFileSha256(path, &sha, &size, &error), qPrintable(error));
        QCOMPARE(size, content.size());
        QCOMPARE(sha.toLatin1(), QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex());
    }

    void serverReleaseParsing()
    {
        const QByteArray json = QStringLiteral(
            "[{\"tag_name\":\"v1.1.0\",\"draft\":false,\"prerelease\":false,\"assets\":["
            "{\"name\":\"BeamEdge-Server-1.1.0-aarch64.tar.gz\",\"size\":11841863,"
            "\"browser_download_url\":\"https://example/pkg-1.1.0\"},"
            "{\"name\":\"SHA256SUMS.txt\",\"size\":103,"
            "\"browser_download_url\":\"https://example/sums-1.1.0\"}]},"
            "{\"tag_name\":\"v1.0.0\",\"draft\":false,\"prerelease\":true,\"assets\":["
            "{\"name\":\"BeamEdge-Server-1.0.0-aarch64.tar.gz\",\"size\":11826974,"
            "\"browser_download_url\":\"https://example/pkg-1.0.0\"},"
            "{\"name\":\"SHA256SUMS.txt\",\"size\":103,"
            "\"browser_download_url\":\"https://example/sums-1.0.0\"}]},"
            "{\"tag_name\":\"v0.9.0\",\"draft\":true,\"assets\":[]},"
            "{\"tag_name\":\"v0.8.0\",\"draft\":false,\"assets\":["
            "{\"name\":\"BeamEdge-Server-0.8.0-aarch64.tar.gz\",\"size\":1,"
            "\"browser_download_url\":\"https://example/pkg-0.8.0\"}]}]").toUtf8();
        QString error;
        const QList<beamedge::client::ServerReleaseInfo> releases =
            beamedge::client::parseServerReleases(json, &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(releases.size(), 2);
        QCOMPARE(releases.at(0).version, QStringLiteral("1.1.0"));
        QCOMPARE(releases.at(0).tag, QStringLiteral("v1.1.0"));
        QCOMPARE(releases.at(0).packageName, QStringLiteral("BeamEdge-Server-1.1.0-aarch64.tar.gz"));
        QCOMPARE(releases.at(0).checksumUrl, QStringLiteral("https://example/sums-1.1.0"));
        QCOMPARE(releases.at(0).packageSize, qint64(11841863));
        QVERIFY(!releases.at(0).prerelease);
        QVERIFY(releases.at(1).prerelease);

        QVERIFY(beamedge::client::parseServerReleases(QByteArray("{}"), &error).isEmpty());
        QVERIFY(!error.isEmpty());
    }

    void updateClientProtocol()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("BeamEdge-Server-test-aarch64.tar.gz"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QByteArray content;
        for (int i = 0; i < 15000; ++i)
            content.append(static_cast<char>(i & 0xFF));
        QVERIFY(file.write(content) == content.size());
        file.close();
        const QString expected_sha = QString::fromLatin1(
            QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex());

        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        QTcpSocket *peer = nullptr;
        QByteArray receive_buffer;
        QByteArray uploaded;
        QObject::connect(&server, &QTcpServer::newConnection, [&]()
                         {
                             peer = server.nextPendingConnection();
                             QVERIFY(peer != nullptr);
                             QObject::connect(peer, &QTcpSocket::readyRead, [&]()
                                              {
                                                  receive_buffer.append(peer->readAll());
                                                  while (true)
                                                  {
                                                      beamedge::client::FrameHeader header;
                                                      QString error;
                                                      if (receive_buffer.size() < 40 ||
                                                          !beamedge::client::decodeFrameHeader(receive_buffer.left(40), &header, &error))
                                                          return;
                                                      const int total = 40 + static_cast<int>(header.payloadBytes);
                                                      if (receive_buffer.size() < total)
                                                          return;
                                                      const QByteArray payload = receive_buffer.mid(40, static_cast<int>(header.payloadBytes));
                                                      receive_buffer.remove(0, total);
                                                      if (header.type == beamedge::client::MessageType::UpdateHello)
                                                      {
                                                          const QByteArray response = QJsonDocument(QJsonObject{
                                                              {"ok", true},
                                                              {"resume_offset", "0"},
                                                              {"chunk_size", "4096"}}).toJson(QJsonDocument::Compact);
                                                          peer->write(MakeFrame(beamedge::client::MessageType::UpdateReady,
                                                                                0, 0, 0, response));
                                                      }
                                                      else if (header.type == beamedge::client::MessageType::UpdateChunk)
                                                      {
                                                          QCOMPARE(header.sequence, static_cast<quint64>(uploaded.size()));
                                                          uploaded.append(payload);
                                                          const QByteArray response = QJsonDocument(QJsonObject{
                                                              {"ok", true},
                                                              {"received", QString::number(uploaded.size())}}).toJson(QJsonDocument::Compact);
                                                          peer->write(MakeFrame(beamedge::client::MessageType::UpdateAck,
                                                                                header.requestId, 0, 0, response));
                                                      }
                                                      else if (header.type == beamedge::client::MessageType::UpdateFinish)
                                                      {
                                                          const QByteArray response = QJsonDocument(QJsonObject{
                                                              {"ok", true},
                                                              {"state", "applying"},
                                                              {"info", "verified"}}).toJson(QJsonDocument::Compact);
                                                          peer->write(MakeFrame(beamedge::client::MessageType::UpdateResult,
                                                                                0, 0, 0, response));
                                                      }
                                                  }
                                              });
                         });

        beamedge::client::UpdateClient update_client;
        QSignalSpy finished(&update_client, &beamedge::client::UpdateClient::finished);
        update_client.start(QStringLiteral("127.0.0.1"), server.serverPort(),
                            QStringLiteral("beamedge-update"), path, expected_sha, 4096, 3000);
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() >= 1, 5000);
        const QList<QVariant> args = finished.takeFirst();
        QVERIFY2(args.at(0).toBool(), qPrintable(args.at(2).toString()));
        QCOMPARE(args.at(1).toString(), QStringLiteral("applying"));
        QCOMPARE(uploaded, content);
        server.close();
    }

    void updaterControlClientProtocol()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        QList<QPair<QString, QJsonObject>> received_requests;
        QObject::connect(&server, &QTcpServer::newConnection, [&]()
                         {
                             QTcpSocket *peer = server.nextPendingConnection();
                             QVERIFY(peer != nullptr);
                             auto buffer = std::make_shared<QByteArray>();
                             QObject::connect(peer, &QTcpSocket::readyRead, [&, peer, buffer]()
                                              {
                                                  buffer->append(peer->readAll());
                                                  while (buffer->size() >= 40)
                                                  {
                                                      beamedge::client::FrameHeader header;
                                                      QString error;
                                                      if (!beamedge::client::decodeFrameHeader(buffer->left(40), &header, &error))
                                                          return;
                                                      const int total = 40 + static_cast<int>(header.payloadBytes);
                                                      if (buffer->size() < total)
                                                          return;
                                                      const QByteArray payload = buffer->mid(40, static_cast<int>(header.payloadBytes));
                                                      buffer->remove(0, total);
                                                      if (header.type != beamedge::client::MessageType::ControlRequest)
                                                          continue;
                                                      const QJsonObject request =
                                                          QJsonDocument::fromJson(payload).object();
                                                      const QString cmd = request.value(QStringLiteral("cmd")).toString();
                                                      const QJsonObject params =
                                                          request.value(QStringLiteral("params")).toObject();
                                                      received_requests.append({cmd, params});
                                                      QJsonObject response_params;
                                                      int error_code = 0;
                                                      bool ok = true;
                                                      QString info;
                                                      if (cmd == QStringLiteral("update_status"))
                                                      {
                                                          response_params["state"] = QStringLiteral("prepared");
                                                          response_params["from_version"] = QStringLiteral("1.2.2");
                                                          response_params["to_version"] = QStringLiteral("1.3.0");
                                                          response_params["message"] = QStringLiteral("ready");
                                                          response_params["current_version"] = QStringLiteral("1.2.2");
                                                      }
                                                      else if (cmd == QStringLiteral("update_prepare"))
                                                      {
                                                          response_params["update_port"] = QStringLiteral("18083");
                                                          response_params["current_version"] = QStringLiteral("1.2.2");
                                                          response_params["max_chunk_bytes"] = QStringLiteral("1048576");
                                                      }
                                                      else if (cmd == QStringLiteral("update_cancel"))
                                                      {
                                                          ok = false;
                                                          error_code = 7;
                                                          info = QStringLiteral("unauthorized");
                                                      }
                                                      QJsonObject response;
                                                      response["ok"] = ok;
                                                      response["cmd"] = cmd;
                                                      response["error"] = error_code;
                                                      response["info"] = info;
                                                      response["params"] = response_params;
                                                      peer->write(MakeFrame(
                                                          beamedge::client::MessageType::ControlResponse,
                                                          header.requestId, 0, 0,
                                                          QJsonDocument(response).toJson(QJsonDocument::Compact)));
                                                  }
                                              });
                         });

        beamedge::client::UpdaterControlClient updater_client;
        QSignalSpy finished(&updater_client, &beamedge::client::UpdaterControlClient::finished);

        updater_client.request(QStringLiteral("127.0.0.1"), server.serverPort(),
                               QStringLiteral("update_status"), QJsonObject(), 3000);
        QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 5000);
        QList<QVariant> args = finished.takeFirst();
        QVERIFY(args.at(0).toBool());
        QCOMPARE(args.at(1).toInt(), 0);
        QCOMPARE(args.at(2).toString(), QStringLiteral("update_status"));
        QCOMPARE(args.at(4).toJsonObject().value(QStringLiteral("state")).toString(),
                 QStringLiteral("prepared"));

        QJsonObject prepare_params;
        prepare_params["token"] = QStringLiteral("beamedge-update");
        prepare_params["force"] = QStringLiteral("1");
        updater_client.request(QStringLiteral("127.0.0.1"), server.serverPort(),
                               QStringLiteral("update_prepare"), prepare_params, 3000);
        QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 5000);
        args = finished.takeFirst();
        QVERIFY(args.at(0).toBool());
        QCOMPARE(args.at(2).toString(), QStringLiteral("update_prepare"));
        QCOMPARE(args.at(4).toJsonObject().value(QStringLiteral("update_port")).toString(),
                 QStringLiteral("18083"));
        QCOMPARE(received_requests.size(), 2);
        QCOMPARE(received_requests.at(1).first, QStringLiteral("update_prepare"));
        QCOMPARE(received_requests.at(1).second.value(QStringLiteral("token")).toString(),
                 QStringLiteral("beamedge-update"));
        QCOMPARE(received_requests.at(1).second.value(QStringLiteral("force")).toString(),
                 QStringLiteral("1"));

        QJsonObject cancel_params;
        cancel_params["token"] = QStringLiteral("wrong");
        updater_client.request(QStringLiteral("127.0.0.1"), server.serverPort(),
                               QStringLiteral("update_cancel"), cancel_params, 3000);
        QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 5000);
        args = finished.takeFirst();
        QVERIFY(!args.at(0).toBool());
        QCOMPARE(args.at(1).toInt(), 7);
        QCOMPARE(args.at(2).toString(), QStringLiteral("update_cancel"));
        QCOMPARE(args.at(3).toString(), QStringLiteral("unauthorized"));
        server.close();
    }

    void bfAndScanFrames()
    {
        const QVector<qint32> samples = {0x00010000, -65536, 0, 131072};
        const QByteArray payload = MakeBfPayload(10000000, samples);
        const QByteArray frame = MakeFrame(beamedge::client::MessageType::BfData, 0, 7, 123456789, payload);
        beamedge::client::FrameHeader header;
        QString error;
        QVERIFY(beamedge::client::decodeFrameHeader(frame.left(40), &header, &error));
        beamedge::client::BeamFrame beam;
        QVERIFY(beamedge::client::parseBfFrame(header, frame.mid(40), &beam, &error));
        QCOMPARE(beam.sequence, 7u);
        QCOMPARE(beam.sampleRateMilliHz, 10000000u);
        QCOMPARE(beam.samples.size(), 4);
        QCOMPARE(beam.samples[0], 65536);
        QCOMPARE(beam.samples[1], -65536);
        QCOMPARE(beam.inferenceIdentity, -1);
        QVERIFY(!beam.inferenceValid);

        const QVector<quint16> values = {0, 32768, 65535};
        const QByteArray scan_payload = MakeScanPayload(70, values);
        const QByteArray scan_frame = MakeFrame(beamedge::client::MessageType::ScanData, 0, 8, 123, scan_payload);
        QVERIFY(beamedge::client::decodeFrameHeader(scan_frame.left(40), &header, &error));
        beamedge::client::ScanFrame scan;
        QVERIFY(beamedge::client::parseScanFrame(header, scan_frame.mid(40), &scan, &error));
        QCOMPARE(scan.pointsHalf, 70u);
        QCOMPARE(scan.dataPoints, 3u);
        QCOMPARE(scan.altMinDeg, 15.0);
        QCOMPARE(scan.values[2], 65535);

        const QVector<qint32> tensor = {1, -2, 3, 4};
        const QByteArray inference_payload = MakeInferencePayload(tensor);
        const QByteArray inference_frame = MakeFrame(beamedge::client::MessageType::InferenceData,
                                                     0, 9, 456, inference_payload);
        QVERIFY(beamedge::client::decodeFrameHeader(inference_frame.left(40), &header, &error));
        beamedge::client::InferenceFrame inference;
        QVERIFY(beamedge::client::parseInferenceFrame(header, inference_frame.mid(40), &inference, &error));
        QCOMPARE(inference.sequence, 9u);
        QCOMPARE(inference.values, tensor);
        QVERIFY2(error.isEmpty(), qPrintable(error));
    }

    void serverLimitsAndDerivedMetrics()
    {
        const QJsonObject json{
            {"min_fs", "10.0"},
            {"max_fs", "120000.0"},
            {"min_frequency", "10.0"},
            {"max_frequency", "60000.0"},
            {"fft_points", "512"},
            {"dma_buffer_points", "8192"},
            {"fir_length", "256"},
            {"fir_min_length", "16"},
            {"fir_max_length", "512"},
            {"inference_frame_time_ms", "15.0"},
            {"inference_enabled", "1"},
            {"max_scan_points", "10000"},
            {"min_scan_alt_deg", "1.0"},
            {"max_wave_velocity", "8000.0"}};
        const auto limits = beamedge::client::parseServerLimits(json);
        QVERIFY(limits.fromServer);
        QCOMPARE(limits.fftPoints, 512);
        QCOMPARE(limits.dmaBufferPoints, 8192);
        QCOMPARE(limits.firLength, 256);
        QCOMPARE(limits.firMinLength, 16);
        QCOMPARE(limits.firMaxLength, 512);
        QCOMPARE(limits.minScanAltDeg, 1.0);
        QCOMPARE(limits.maxWaveVelocity, 8000.0);
        QVERIFY(limits.inferenceEnabled);

        const auto at_10k = beamedge::client::computeParameterMetrics(
            limits, 10000.0, 500.0, 3000.0, 200.0, 256, 512);
        QVERIFY(std::abs(at_10k.frequencyResolutionHz - 19.53125) < 1e-9);
        QCOMPARE(at_10k.bandBinCount, 128);
        QVERIFY(std::abs(at_10k.snapshotTimeSeconds - 10.24) < 1e-9);
        QVERIFY(std::abs(at_10k.blockPeriodSeconds - 0.8192) < 1e-9);

        const auto at_100k = beamedge::client::computeParameterMetrics(
            limits, 100000.0, 500.0, 3000.0, 200.0, 256, 512);
        QVERIFY(std::abs(at_100k.frequencyResolutionHz - 195.3125) < 1e-9);
        QCOMPARE(at_100k.bandBinCount, 13);
        QCOMPARE(at_100k.inferenceFrameSamples, 1500);
        QVERIFY(!at_100k.inferenceBufferTooShort);
        QVERIFY(std::abs(at_100k.snapshotTimeSeconds - 1.024) < 1e-9);
        QVERIFY(std::abs(at_100k.blockPeriodSeconds - 0.08192) < 1e-9);
        QVERIFY(std::abs(at_100k.receiveQueueSeconds - 20.97152) < 1e-9);
        QVERIFY(std::abs(at_100k.recordingQueueSeconds - 41.94304) < 1e-9);

        auto short_dma = limits;
        short_dma.dmaBufferPoints = 1024;
        const auto short_metrics = beamedge::client::computeParameterMetrics(
            short_dma, 100000.0, 500.0, 3000.0, 200.0, 256, 512);
        QVERIFY(short_metrics.inferenceBufferTooShort);

        const auto defaults = beamedge::client::parseServerLimits(QJsonObject());
        QVERIFY(!defaults.fromServer);
        QCOMPARE(defaults.fftPoints, 1024);
        QCOMPARE(defaults.minScanAltDeg, 1.0);
        QCOMPARE(defaults.minSamplingFrequencyHz, 10.0);
    }

    void inferenceNormalization()
    {
        const QVector<qint32> values = {-1, 0, 1};
        const QVector<double> percent = beamedge::client::normalizeInferencePercent(values);
        QCOMPARE(percent.size(), 3);
        QVERIFY(std::abs(percent.at(0) - 0.0) < 1e-9);
        QVERIFY(std::abs(percent.at(1) - 50.0) < 1e-9);
        QVERIFY(std::abs(percent.at(2) - 100.0) < 1e-9);
        QCOMPARE(beamedge::client::inferenceArgMax(values), 2);

        const QVector<double> flat = beamedge::client::normalizeInferencePercent({5, 5});
        QCOMPARE(flat, QVector<double>({0.0, 0.0}));

        const QVector<double> single = beamedge::client::normalizeInferencePercent({5});
        QCOMPARE(single, QVector<double>({100.0}));
        QCOMPARE(beamedge::client::inferenceArgMax({}), -1);
        QVERIFY(std::abs(beamedge::client::inferenceQ31ToDouble(0x40000000) - 0.5) < 1e-9);
    }

    void fibonacciGridCounts()
    {
        QCOMPARE(beamedge::client::fibonacciGrid(100, 15.0).size(), 75);
        QCOMPARE(beamedge::client::fibonacciGrid(70, 15.0).size(), 53);
        QCOMPARE(beamedge::client::fibonacciGrid(100, 0.0).size(), 101);
    }

    void waveformRing()
    {
        beamedge::client::WaveformBuffer buffer;
        buffer.configure(1000.0, 1);
        QCOMPARE(buffer.capacity(), 1024);
        beamedge::client::BeamFrame frame;
        frame.sampleRateMilliHz = 1000000;
        frame.samples.resize(1500);
        for (int i = 0; i < frame.samples.size(); i++)
            frame.samples[i] = i;
        QVERIFY(buffer.append(frame));
        QCOMPARE(buffer.count(), 1024);
        QCOMPARE(buffer.firstSampleIndex(), 476);
        QCOMPARE(buffer.lastSampleIndex(), 1500);
        float value = 0.0f;
        QVERIFY(!buffer.sampleAt(475, &value));
        QVERIFY(buffer.sampleAt(476, &value));
        QCOMPARE(value, static_cast<float>(476) / 65536.0f);
        QVERIFY(buffer.sampleAt(1499, &value));
        QCOMPARE(value, static_cast<float>(1499) / 65536.0f);

        beamedge::client::WaveformBuffer playback;
        QVERIFY(playback.configureSamples(10000.0, 4096));
        QCOMPARE(playback.capacity(), 4096);
        QCOMPARE(playback.sampleRateHz(), 10000.0);
        beamedge::client::BeamFrame playback_frame;
        playback_frame.sampleRateMilliHz = 10000000;
        playback_frame.samples = {32768};
        QVERIFY(playback.append(playback_frame));
        QVERIFY(playback.sampleAt(0, &value));
        QCOMPARE(value, 0.5f);
    }



    void recordingWriterWritesFile()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("test"));
        beamedge::client::RecordingWriter writer;
        QJsonObject metadata;
        metadata["sample_rate_millihz"] = 10000000;
        QVERIFY2(writer.start(path, metadata, 8), qPrintable(writer.lastError()));
        beamedge::client::BeamFrame frame;
        frame.sequence = 1;
        frame.timestampNs = 111;
        frame.sampleRateMilliHz = 10000000;
        frame.samples = {65536, -65536, 0};
        writer.enqueue(frame);
        frame.sequence = 2;
        frame.timestampNs = 222;
        writer.enqueue(frame);
        writer.requestStop();
        writer.wait();
        QVERIFY(!writer.isRunning());
        QVERIFY2(writer.lastError().isEmpty(), qPrintable(writer.lastError()));
        QCOMPARE(writer.framesWritten(), quint64(2));
        const QString file_path = path + QStringLiteral(".ebf");
        QVERIFY(QFile::exists(file_path));
        QFile file(file_path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray all = file.readAll();
        QVERIFY(all.size() > 8);
        QCOMPARE(all.left(8), QByteArray("BEAMBF01"));
        QCOMPARE(static_cast<quint8>(all.at(all.size() - beamedge::client::EBF_FOOTER_SIZE)),
                 beamedge::client::EBF_RECORD_END);

        beamedge::client::EbfReader reader;
        QString error;
        QVERIFY2(reader.open(file_path, &error), qPrintable(error));
        QCOMPARE(reader.version(), quint16(1));
        QCOMPARE(reader.bitsPerSample(), 16);
        beamedge::client::BeamFrame read_frame;
        QVERIFY(reader.next(&read_frame, &error) == beamedge::client::EbfReader::Result::Frame);
        QCOMPARE(read_frame.samples.size(), 3);
        QVERIFY(std::abs(read_frame.samples.at(0) - 65534) <= 2);
        QVERIFY(std::abs(read_frame.samples.at(1) + 65534) <= 2);
        QCOMPARE(read_frame.samples.at(2), 0);
        QVERIFY(reader.next(&read_frame, &error) == beamedge::client::EbfReader::Result::Frame);
        QVERIFY(reader.next(&read_frame, &error) == beamedge::client::EbfReader::Result::End);
        QVERIFY(reader.statistics().hasQuantizationStats);
        QCOMPARE(reader.statistics().bitsPerSample, 16);
        QCOMPARE(reader.statistics().minSample, -65536);
        QCOMPARE(reader.statistics().maxSample, 65536);
        QVERIFY(reader.statistics().quantizationScale > 1.9);
    }

    void hostValidation()
    {
        QVERIFY(beamedge::client::isValidHost(QStringLiteral("192.168.50.10")));
        QVERIFY(beamedge::client::isValidHost(QStringLiteral("localhost")));
        QVERIFY(beamedge::client::isValidHost(QStringLiteral("board.local")));
        QVERIFY(beamedge::client::isValidHost(QStringLiteral("::1")));
        QVERIFY(!beamedge::client::isValidHost(QString()));
        QVERIFY(!beamedge::client::isValidHost(QStringLiteral("http://x")));
        QVERIFY(!beamedge::client::isValidHost(QStringLiteral("bad host")));
        QVERIFY(!beamedge::client::isValidHost(QStringLiteral("bad_host")));
        QVERIFY(!beamedge::client::isValidHost(QStringLiteral("-bad.example")));
        QVERIFY(!beamedge::client::isValidHost(QStringLiteral("bad-.example")));
        QVERIFY(!beamedge::client::isValidHost(QStringLiteral("192.168.50.10:8080")));
    }

    void recordingNaming()
    {
        QCOMPARE(beamedge::client::makeTaskId(1700001234), QStringLiteral("1234"));
        QCOMPARE(beamedge::client::makeTaskId(1700000000), QStringLiteral("0000"));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QCOMPARE(beamedge::client::nextRecordingIndex(dir.path(), QStringLiteral("1234")), 1);
        QCOMPARE(beamedge::client::recordingFilePath(dir.path(), QStringLiteral("1234"), 1),
                 QDir(dir.path()).filePath(QStringLiteral("task1234_id1.ebf")));

        QFile first(dir.filePath(QStringLiteral("task1234_id1.ebf")));
        QVERIFY(first.open(QIODevice::WriteOnly));
        first.close();
        QFile third_part(dir.filePath(QStringLiteral("task1234_id3.ebf.part")));
        QVERIFY(third_part.open(QIODevice::WriteOnly));
        third_part.close();
        QFile other(dir.filePath(QStringLiteral("task9999_id8.ebf")));
        QVERIFY(other.open(QIODevice::WriteOnly));
        other.close();

        QCOMPARE(beamedge::client::nextRecordingIndex(dir.path(), QStringLiteral("1234")), 4);
        QCOMPARE(beamedge::client::nextRecordingIndex(dir.path(), QStringLiteral("1234"), 10), 10);

        QCOMPARE(beamedge::client::nextScanRecordingIndex(dir.path(), QStringLiteral("1234")), 1);
        QCOMPARE(beamedge::client::scanRecordingFilePath(dir.path(), QStringLiteral("1234"), 1),
                 QDir(dir.path()).filePath(QStringLiteral("task1234_scan1.escn")));
        QFile scan_second(dir.filePath(QStringLiteral("task1234_scan2.escn.part")));
        QVERIFY(scan_second.open(QIODevice::WriteOnly));
        scan_second.close();
        QCOMPARE(beamedge::client::nextScanRecordingIndex(dir.path(), QStringLiteral("1234")), 3);
    }

    void frameQueueTakeLatest()
    {
        beamedge::client::FrameQueue<int> queue(8);
        int value = 0;
        QVERIFY(!queue.takeLatest(&value));
        queue.push(1);
        queue.push(2);
        queue.push(3);
        QCOMPARE(queue.size(), 3);
        QVERIFY(queue.takeLatest(&value));
        QCOMPARE(value, 3);
        QCOMPARE(queue.size(), 0);
        QCOMPARE(queue.taken(), quint64(1));
        QCOMPARE(queue.dropped(), quint64(2));
        QCOMPARE(queue.pushed(), quint64(3));
        QVERIFY(!queue.takeLatest(&value));
    }

    void configRoundTrip()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("config/client_config.json"));

        beamedge::client::AppConfig config;
        config.host = QStringLiteral("10.1.2.3");
        config.port = 12345;
        config.updatePort = 18081;
        config.connectTimeoutMs = 1500;
        config.commandTimeoutMs = 6000;
        config.historySeconds = 120;
        config.defaultWindowSeconds = 20;
        config.beamQueueFrames = 128;
        config.recordingDirectory = dir.filePath(QStringLiteral("recordings"));
        config.recordingBitDepth = 32;
        config.scanPointsHalf = 123;
        config.scanAltMinDeg = 5.5;
        config.scanAlgorithm = QStringLiteral("cbf");
        config.scanTaper = QStringLiteral("none");
        config.scanWeighting = QStringLiteral("a");
        config.algorithmSamplingFrequency = 60000.0;
        config.algorithmWaveVelocity = 343.0;
        config.algorithmLowerFrequency = 20.0;
        config.algorithmUpperFrequency = 10000.0;
        config.algorithmSnapshotWindow = 30.0;
        config.algorithmCovarianceAverage = 0.5;
        config.hasAlgorithmSettings = true;
        config.language = QStringLiteral("en");
        config.theme = QStringLiteral("light");
        config.mutualExclusion = true;
        config.powerMode = QStringLiteral("balanced");
        config.hasUiSettings = true;

        QString error;
        QVERIFY2(beamedge::client::saveAppConfigTo(config, path, &error), qPrintable(error));
        QVERIFY(QFile::exists(path));

        QFile first_config(path);
        QVERIFY(first_config.open(QIODevice::ReadOnly));
        const QByteArray first_json = first_config.readAll();
        first_config.close();
        QVERIFY2(beamedge::client::saveAppConfigTo(config, path, &error), qPrintable(error));
        QFile second_config(path);
        QVERIFY(second_config.open(QIODevice::ReadOnly));
        QCOMPARE(second_config.readAll(), first_json);
        second_config.close();

        bool created = true;
        const beamedge::client::AppConfig loaded = beamedge::client::loadAppConfigFrom(path, &created, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(!created);
        QCOMPARE(loaded.host, config.host);
        QCOMPARE(loaded.port, quint16(12345));
        QCOMPARE(loaded.updatePort, quint16(18081));
        QCOMPARE(beamedge::client::AppConfig().updatePort, beamedge::client::defaultUpdatePort());
        QCOMPARE(loaded.connectTimeoutMs, 1500);
        QCOMPARE(loaded.commandTimeoutMs, 6000);
        QCOMPARE(loaded.historySeconds, 120);
        QCOMPARE(loaded.defaultWindowSeconds, 20);
        QCOMPARE(loaded.beamQueueFrames, 128);
        QCOMPARE(loaded.recordingDirectory, config.recordingDirectory);
        QCOMPARE(loaded.recordingBitDepth, 32);
        QCOMPARE(loaded.scanPointsHalf, 123);
        QCOMPARE(loaded.scanAltMinDeg, 5.5);
        QCOMPARE(loaded.scanAlgorithm, QStringLiteral("cbf"));
        QCOMPARE(loaded.scanTaper, QStringLiteral("none"));
        QCOMPARE(loaded.scanWeighting, QStringLiteral("A"));
        QVERIFY(loaded.hasAlgorithmSettings);
        QVERIFY(loaded.hasUiSettings);
        QCOMPARE(loaded.algorithmSamplingFrequency, 60000.0);
        QCOMPARE(loaded.algorithmWaveVelocity, 343.0);
        QCOMPARE(loaded.algorithmLowerFrequency, 20.0);
        QCOMPARE(loaded.algorithmUpperFrequency, 10000.0);
        QCOMPARE(loaded.algorithmSnapshotWindow, 30.0);
        QCOMPARE(loaded.algorithmCovarianceAverage, 0.5);
        QCOMPARE(loaded.language, QStringLiteral("en"));
        QCOMPARE(loaded.theme, QStringLiteral("light"));
        QVERIFY(loaded.mutualExclusion);
        QCOMPARE(loaded.powerMode, QStringLiteral("balanced"));
        QCOMPARE(beamedge::client::AppConfig().powerMode, QStringLiteral("performance"));
        QCOMPARE(beamedge::client::AppConfig().recordingBitDepth, 16);
        QCOMPARE(beamedge::client::AppConfig().scanAlgorithm, QStringLiteral("cbf"));
        QCOMPARE(beamedge::client::AppConfig().scanTaper, QStringLiteral("chebyshev"));
        QCOMPARE(beamedge::client::AppConfig().scanWeighting, QStringLiteral("Z"));

        const QString legacy_path = dir.filePath(QStringLiteral("legacy/client_config.json"));
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("legacy"))));
        QFile legacy(legacy_path);
        QVERIFY(legacy.open(QIODevice::WriteOnly));
        QVERIFY(legacy.write(QByteArrayLiteral(
            "{\"config_version\":1,\"server\":{\"host\":\"10.0.0.5\",\"port\":9000}}")) > 0);
        legacy.close();
        bool legacy_created = true;
        const beamedge::client::AppConfig legacy_config =
            beamedge::client::loadAppConfigFrom(legacy_path, &legacy_created, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(!legacy_created);
        QCOMPARE(legacy_config.host, QStringLiteral("10.0.0.5"));
        QVERIFY(!legacy_config.hasAlgorithmSettings);
        QVERIFY(!legacy_config.hasUiSettings);
        QCOMPARE(legacy_config.language, QStringLiteral("zh"));
        QCOMPARE(legacy_config.theme, QStringLiteral("dark"));

        const QString new_path = dir.filePath(QStringLiteral("new/sub/client_config.json"));
        bool created_new = false;
        const beamedge::client::AppConfig created_config =
            beamedge::client::loadAppConfigFrom(new_path, &created_new, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(created_new);
        QVERIFY(QFile::exists(new_path));
        QCOMPARE(created_config.host, beamedge::client::defaultServerHost());
        QCOMPARE(created_config.port, beamedge::client::defaultServerPort());
        QVERIFY(created_config.historySeconds >= 5);
        QVERIFY(created_config.defaultWindowSeconds >= 1);

        const QString legacy_scan_path = dir.filePath(QStringLiteral("legacy_scan/client_config.json"));
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("legacy_scan"))));
        QFile legacy_scan(legacy_scan_path);
        QVERIFY(legacy_scan.open(QIODevice::WriteOnly));
        QVERIFY(legacy_scan.write(QByteArrayLiteral(
            "{\"config_version\":1,\"performance\":{\"power_mode\":\"turbo\"},"
            "\"scan\":{\"points_half\":64,"
            "\"alt_min_deg\":4,\"algorithm\":\"mvdr_dl\","
            "\"taper\":\"chebyshev\",\"weighting\":\"Z\"}}")) > 0);
        legacy_scan.close();
        bool legacy_scan_created = true;
        const beamedge::client::AppConfig legacy_scan_config =
            beamedge::client::loadAppConfigFrom(legacy_scan_path, &legacy_scan_created, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(!legacy_scan_created);
        QCOMPARE(legacy_scan_config.scanPointsHalf, 64);
        // BeamEdge Server v1.3.3+ only supports CBF scanning.
        QCOMPARE(legacy_scan_config.scanAlgorithm, QStringLiteral("cbf"));
        QCOMPARE(legacy_scan_config.scanTaper, QStringLiteral("chebyshev"));
        QCOMPARE(legacy_scan_config.powerMode, QStringLiteral("performance"));
    }

    void scanRecordingPowerAndCsv()
    {
        const int points_half = 100;
        const double alt_min = 15.0;
        const QVector<beamedge::client::GridPoint> grid =
            beamedge::client::fibonacciGrid(points_half, alt_min);
        QCOMPARE(grid.size(), 75);

        beamedge::client::ScanFrame frame;
        frame.sequence = 7;
        frame.timestampNs = 123456789;
        frame.pointsHalf = static_cast<quint32>(points_half);
        frame.dataPoints = static_cast<quint32>(grid.size());
        frame.sampleRateMilliHz = 10000000;
        frame.altMinDeg = alt_min;
        frame.minPowerDb = -30.0;
        frame.maxPowerDb = 12.0;
        frame.values.resize(grid.size());
        for (int i = 0; i < grid.size(); ++i)
        {
            frame.values[i] = static_cast<quint16>(
                (static_cast<qint64>(i) * 65535) / (grid.size() - 1));
        }
        frame.values[0] = 0;
        frame.values[grid.size() - 1] = 65535;
        frame.arrivalMs = 1700000000000LL;

        QCOMPARE(frame.splDbAt(0), -30.0);
        QVERIFY(std::abs(frame.splDbAt(grid.size() - 1) - 12.0) < 1e-9);
        QVERIFY(std::abs(frame.soundPressurePaAt(0) - 20e-6 * std::pow(10.0, -1.5)) < 1e-15);
        QVERIFY(std::abs(frame.soundPressurePaAt(grid.size() - 1) -
                         20e-6 * std::pow(10.0, 0.6)) < 1e-9);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString base_path = dir.filePath(QStringLiteral("scan_test"));
        const QString final_path = base_path + QStringLiteral(".escn");

        beamedge::client::ScanRecordingWriter writer;
        QJsonObject metadata;
        metadata["server"] = "127.0.0.1:18080";
        QVERIFY2(writer.start(base_path, metadata, 8), qPrintable(writer.lastError()));
        writer.enqueue(frame);
        frame.sequence = 8;
        frame.timestampNs = 223456789;
        frame.arrivalMs += 1000;
        writer.enqueue(frame);
        writer.requestStop();
        writer.wait();
        QVERIFY(!writer.isRunning());
        QVERIFY2(writer.lastError().isEmpty(), qPrintable(writer.lastError()));
        QCOMPARE(writer.framesWritten(), quint64(2));
        QVERIFY(QFile::exists(final_path));

        beamedge::client::ScanReader reader;
        QString error;
        QVERIFY2(reader.open(final_path, &error), qPrintable(error));
        beamedge::client::ScanFrame read_frame;
        QVERIFY(reader.next(&read_frame, &error) == beamedge::client::ScanReader::Result::Frame);
        QCOMPARE(read_frame.pointsHalf, static_cast<quint32>(points_half));
        QCOMPARE(read_frame.dataPoints, static_cast<quint32>(grid.size()));
        QCOMPARE(read_frame.values.size(), grid.size());
        QCOMPARE(read_frame.altMinDeg, alt_min);
        QCOMPARE(read_frame.minPowerDb, -30.0);
        QCOMPARE(read_frame.maxPowerDb, 12.0);
        QVERIFY(std::abs(read_frame.splDbAt(grid.size() - 1) - 12.0) < 0.002);
        QVERIFY(reader.next(&read_frame, &error) == beamedge::client::ScanReader::Result::Frame);
        const beamedge::client::ScanFrame saved_frame = read_frame;
        QVERIFY(reader.next(&read_frame, &error) == beamedge::client::ScanReader::Result::End);
        QVERIFY(reader.statistics().hasFooter);
        QVERIFY(!reader.statistics().truncated);
        QCOMPARE(reader.statistics().frameCount, quint64(2));

        const QString csv_path = dir.filePath(QStringLiteral("scan_test.csv"));
        QVERIFY2(beamedge::client::exportScanFrameToCsv(saved_frame, csv_path, &error),
                 qPrintable(error));
        QFile csv(csv_path);
        QVERIFY(csv.open(QIODevice::ReadOnly));
        const QByteArray csv_data = csv.readAll();
        const QList<QByteArray> lines = csv_data.split('\n');
        int data_rows = 0;
        for (const QByteArray &line : lines)
        {
            if (line.isEmpty())
                continue;
            if (data_rows == 0)
                QCOMPARE(line, QByteArray("alt,az,spl_db"));
            QCOMPARE(static_cast<int>(line.count(',')), 2);
            ++data_rows;
        }
        QCOMPARE(data_rows, grid.size() + 1);
    }

    void ebfReaderAndCsvExport()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString ebf_path = dir.filePath(QStringLiteral("readback.ebf"));

        QJsonObject metadata;
        metadata["server"] = "127.0.0.1:18080";
        metadata["sample_rate_millihz"] = 10000000;

        beamedge::client::BeamFrame first;
        first.sequence = 4;
        first.timestampNs = 123;
        first.sampleRateMilliHz = 10000000;
        first.inferenceIdentity = 7;
        first.inferenceValid = true;
        first.samples = {65536, -65536, 32768};

        beamedge::client::BeamFrame second;
        second.sequence = 5;
        second.timestampNs = 456;
        second.sampleRateMilliHz = 10000000;
        second.inferenceIdentity = -1;
        second.inferenceValid = false;
        second.samples = {131072};

        QFile file(ebf_path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(beamedge::client::makeEbfFileHeader(metadata, 32));
        file.write(beamedge::client::makeEbfRecord(first, 32));
        file.write(beamedge::client::makeEbfRecord(second, 32));
        file.write(beamedge::client::makeEbfFooter(2, 16, 456));
        file.close();

        beamedge::client::EbfReader reader;
        QString error;
        QVERIFY2(reader.open(ebf_path, &error), qPrintable(error));
        QCOMPARE(reader.metadata().value("server").toString(), QStringLiteral("127.0.0.1:18080"));

        beamedge::client::BeamFrame frame;
        QVERIFY(reader.next(&frame, &error) == beamedge::client::EbfReader::Result::Frame);
        QCOMPARE(frame.sequence, 4u);
        QCOMPARE(frame.timestampNs, quint64(123));
        QCOMPARE(frame.samples.size(), 3);
        QCOMPARE(frame.samples.at(0), 65536);
        QCOMPARE(frame.samples.at(1), -65536);
        QCOMPARE(frame.inferenceIdentity, 7);
        QVERIFY(frame.inferenceValid);

        QVERIFY(reader.next(&frame, &error) == beamedge::client::EbfReader::Result::Frame);
        QCOMPARE(frame.sequence, 5u);
        QCOMPARE(frame.samples.size(), 1);
        QCOMPARE(frame.samples.at(0), 131072);
        QCOMPARE(frame.inferenceIdentity, -1);
        QVERIFY(!frame.inferenceValid);

        QVERIFY(reader.next(&frame, &error) == beamedge::client::EbfReader::Result::End);
        QVERIFY(error.isEmpty());
        QCOMPARE(reader.statistics().frameCount, quint64(2));
        QCOMPARE(reader.statistics().sampleCount, quint64(4));
        QVERIFY(reader.statistics().hasFooter);
        QVERIFY(!reader.statistics().truncated);

        const QString csv_path = dir.filePath(QStringLiteral("readback.csv"));
        beamedge::client::EbfCsvExportResult result;
        QVERIFY2(beamedge::client::exportEbfToCsv(ebf_path, csv_path, &error,
                                               beamedge::client::EbfCsvProgress(), &result),
                 qPrintable(error));
        QCOMPARE(result.frames, quint64(2));
        QCOMPARE(result.rows, quint64(4));
        QVERIFY(!result.truncated);
        QVERIFY(result.hasFooter);

        QFile csv(csv_path);
        QVERIFY(csv.open(QIODevice::ReadOnly));
        const QByteArray all = csv.readAll();
        QVERIFY(all.contains("frame_index,sequence,timestamp_ns"));
        QVERIFY(all.contains("# source="));
        QVERIFY(all.contains("0.500000000"));
        QVERIFY(all.contains("-65536"));
        int data_lines = 0;
        const QList<QByteArray> lines = all.split('\n');
        for (const QByteArray &line : lines)
        {
            if (!line.isEmpty() && !line.startsWith('#'))
                ++data_lines;
        }
        QCOMPARE(data_lines, 5); /* header + 4 rows */

        const QString partial_path = dir.filePath(QStringLiteral("partial.ebf"));
        QFile partial(partial_path);
        QVERIFY(partial.open(QIODevice::WriteOnly));
        partial.write(beamedge::client::makeEbfFileHeader(metadata, 32));
        partial.write(beamedge::client::makeEbfRecord(first, 32));
        const QByteArray second_record = beamedge::client::makeEbfRecord(second, 32);
        partial.write(second_record.left(10));
        partial.close();

        beamedge::client::EbfReader partial_reader;
        QVERIFY2(partial_reader.open(partial_path, &error), qPrintable(error));
        QVERIFY(partial_reader.next(&frame, &error) == beamedge::client::EbfReader::Result::Frame);
        QVERIFY(partial_reader.next(&frame, &error) == beamedge::client::EbfReader::Result::End);
        QVERIFY(partial_reader.statistics().truncated);
        QVERIFY(!partial_reader.statistics().hasFooter);
        QCOMPARE(partial_reader.statistics().frameCount, quint64(1));
    }

    void controlClientLoopback()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        QTcpSocket *peer = nullptr;
        QByteArray receive_buffer;
        QByteArray model_payload;
        QObject::connect(&server, &QTcpServer::newConnection, [&]()
                         {
                             peer = server.nextPendingConnection();
                             QVERIFY(peer != nullptr);
                             QObject::connect(peer, &QTcpSocket::readyRead, [&]()
                                              {
                                                  receive_buffer.append(peer->readAll());
                                                  while (true)
                                                  {
                                                      beamedge::client::FrameHeader header;
                                                      QString error;
                                                      if (receive_buffer.size() < 40 ||
                                                          !beamedge::client::decodeFrameHeader(receive_buffer.left(40), &header, &error))
                                                          return;
                                                      const int total = 40 + static_cast<int>(header.payloadBytes);
                                                      if (receive_buffer.size() < total)
                                                          return;
                                                      const QByteArray payload = receive_buffer.mid(40, static_cast<int>(header.payloadBytes));
                                                      receive_buffer.remove(0, total);
                                                      if (header.type == beamedge::client::MessageType::ModelData)
                                                      {
                                                          model_payload = payload;
                                                          continue;
                                                      }
                                                      if (header.type != beamedge::client::MessageType::ControlRequest)
                                                          continue;
                                                      const QJsonObject request = QJsonDocument::fromJson(payload).object();
                                                      const QString cmd = request.value("cmd").toString();
                                                      const QJsonObject response{{"ok", true}, {"cmd", cmd}, {"error", 0},
                                                                                 {"info", ""}, {"params", QJsonObject()}};
                                                      const QByteArray response_payload =
                                                          QJsonDocument(response).toJson(QJsonDocument::Compact);
                                                      peer->write(MakeFrame(beamedge::client::MessageType::ControlResponse,
                                                                            header.requestId, 0, 0, response_payload));
                                                  }
                                              });
                         });

        auto beam_queue = std::make_shared<beamedge::client::FrameQueue<beamedge::client::BeamFrame>>(8);
        auto scan_queue = std::make_shared<beamedge::client::FrameQueue<beamedge::client::ScanFrame>>(8);
        auto inference_queue = std::make_shared<beamedge::client::FrameQueue<beamedge::client::InferenceFrame>>(8);
        QThread thread;
        auto *client = new beamedge::client::ControlClient(beam_queue, scan_queue, inference_queue, 1000);
        client->moveToThread(&thread);
        QObject::connect(&thread, &QThread::started, client, &beamedge::client::ControlClient::initialize);
        QSignalSpy responses(client, &beamedge::client::ControlClient::commandFinished);
        struct ThreadCleanup
        {
            QThread &thread;
            beamedge::client::ControlClient *client;
            ~ThreadCleanup()
            {
                if (thread.isRunning() && client != nullptr)
                {
                    QMetaObject::invokeMethod(client, "doShutdown", Qt::BlockingQueuedConnection);
                    thread.quit();
                    thread.wait(3000);
                }
                delete client;
            }
        } cleanup{thread, client};
        thread.start();

        client->connectToServer(QStringLiteral("127.0.0.1"), server.serverPort(), 1000);
        QTRY_VERIFY_WITH_TIMEOUT(client->isConnected(), 3000);
        QTRY_VERIFY_WITH_TIMEOUT(peer != nullptr, 3000);

        client->sendCommand(QStringLiteral("ack"));
        QTRY_COMPARE_WITH_TIMEOUT(responses.count(), 1, 3000);
        const QList<QVariant> response_args = responses.takeFirst();
        QCOMPARE(response_args.at(1).toString(), QStringLiteral("ack"));
        QVERIFY(response_args.at(2).toBool());

        client->sendModelData(QByteArray("model-chunk"));
        QTRY_VERIFY_WITH_TIMEOUT(model_payload == QByteArray("model-chunk"), 3000);

        beamedge::client::BfDataHeader data;
        data.sampleRateMilliHz = 10000000;
        data.sampleCount = 2;
        auto samples = std::make_shared<QVector<qint32>>();
        samples->append(65536);
        samples->append(-65536);
        const QByteArray bf_payload = MakeBfPayload(data.sampleRateMilliHz, *samples);
        peer->write(MakeFrame(beamedge::client::MessageType::BfData, 0, 1, 123, bf_payload));
        QTRY_VERIFY_WITH_TIMEOUT(beam_queue->size() >= 1, 3000);
        beamedge::client::BeamFrame received;
        QVERIFY(beam_queue->tryPop(&received));
        QCOMPARE(received.sequence, 1u);
        QCOMPARE(received.samples.size(), 2);
        QCOMPARE(received.inferenceIdentity, -1);
        QVERIFY(!received.inferenceValid);

        const QVector<qint32> tensor = {10, 20, 30};
        peer->write(MakeFrame(beamedge::client::MessageType::InferenceData, 0, 2, 456,
                              MakeInferencePayload(tensor)));
        QTRY_VERIFY_WITH_TIMEOUT(inference_queue->size() >= 1, 3000);
        beamedge::client::InferenceFrame inference_received;
        QVERIFY(inference_queue->tryPop(&inference_received));
        QCOMPARE(inference_received.sequence, 2u);
        QCOMPARE(inference_received.values, tensor);

        server.close();
    }

    void controlClientHeartbeatTimeout()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        QObject::connect(&server, &QTcpServer::newConnection, [&]()
                         {
                             QTcpSocket *peer = server.nextPendingConnection();
                             QVERIFY(peer != nullptr);
                             /* Accept the TCP connection but never answer heartbeat pings. */
                         });

        auto beam_queue = std::make_shared<beamedge::client::FrameQueue<beamedge::client::BeamFrame>>(8);
        auto scan_queue = std::make_shared<beamedge::client::FrameQueue<beamedge::client::ScanFrame>>(8);
        auto inference_queue = std::make_shared<beamedge::client::FrameQueue<beamedge::client::InferenceFrame>>(8);
        QThread thread;
        auto *client = new beamedge::client::ControlClient(beam_queue, scan_queue, inference_queue,
                                                        1000, 200, 500);
        client->moveToThread(&thread);
        QObject::connect(&thread, &QThread::started, client, &beamedge::client::ControlClient::initialize);
        QSignalSpy changes(client, &beamedge::client::ControlClient::connectionChanged);
        struct ThreadCleanup
        {
            QThread &thread;
            beamedge::client::ControlClient *client;
            ~ThreadCleanup()
            {
                if (thread.isRunning() && client != nullptr)
                {
                    QMetaObject::invokeMethod(client, "doShutdown", Qt::BlockingQueuedConnection);
                    thread.quit();
                    thread.wait(3000);
                }
                delete client;
            }
        } cleanup{thread, client};
        thread.start();

        client->connectToServer(QStringLiteral("127.0.0.1"), server.serverPort(), 1000);
        QTRY_VERIFY_WITH_TIMEOUT(client->isConnected(), 3000);
        QTRY_VERIFY_WITH_TIMEOUT(!client->isConnected(), 3000);
        QTRY_VERIFY_WITH_TIMEOUT(changes.count() >= 3, 3000);

        bool heartbeat_failure = false;
        for (const QList<QVariant> &args : changes)
        {
            if (!args.at(0).toBool() && args.at(1).toString().contains(QStringLiteral("Heartbeat")))
                heartbeat_failure = true;
        }
        QVERIFY(heartbeat_failure);
        server.close();
    }

    void ebfWriteFormat()
    {
        beamedge::client::BeamFrame frame;
        frame.sequence = 3;
        frame.timestampNs = 123456789;
        frame.sampleRateMilliHz = 10000000;
        frame.inferenceIdentity = 5;
        frame.inferenceValid = true;
        frame.samples = {0x00010000, -65536};

        QJsonObject metadata;
        metadata["server"] = "127.0.0.1:18080";
        const QByteArray header16 = beamedge::client::makeEbfFileHeader(metadata, 16);
        QCOMPARE(header16.left(8), QByteArray("BEAMBF01"));
        QCOMPARE(static_cast<quint16>(
                     static_cast<quint8>(header16.at(8)) |
                     (static_cast<quint16>(static_cast<quint8>(header16.at(9))) << 8)),
                 quint16(1));

        beamedge::client::EbfRecordInfo info16;
        const QByteArray record16 = beamedge::client::makeEbfRecord(frame, 16, &info16);
        QCOMPARE(record16.size(), beamedge::client::EBF_RECORD_HEADER_SIZE +
                                      frame.samples.size() * 2);
        QCOMPARE(static_cast<quint8>(record16[0]), beamedge::client::EBF_RECORD_BF);
        QCOMPARE(static_cast<quint8>(record16[1]), quint8(1));
        QCOMPARE(info16.minSample, -65536);
        QCOMPARE(info16.maxSample, 65536);
        QVERIFY(std::abs(info16.scale - 2.0f) < 0.001f);

        beamedge::client::EbfRecordInfo info32;
        const QByteArray record32 = beamedge::client::makeEbfRecord(frame, 32, &info32);
        QCOMPARE(record32.size(), beamedge::client::EBF_RECORD_HEADER_SIZE +
                                      frame.samples.size() * 4);
        QCOMPARE(info32.minSample, -65536);
        QCOMPARE(info32.maxSample, 65536);
        QCOMPARE(info32.scale, 0.0f);

        const QByteArray footer = beamedge::client::makeEbfFooter(
            1, 8, 123456789, -65536, 65536, 2.0f);
        QCOMPARE(footer.size(), beamedge::client::EBF_FOOTER_SIZE);
        QCOMPARE(static_cast<quint8>(footer[0]), beamedge::client::EBF_RECORD_END);
    }

    void ebf16BitRoundTrip()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("quantized.ebf"));

        beamedge::client::BeamFrame frame;
        frame.sequence = 1;
        frame.timestampNs = 1000;
        frame.sampleRateMilliHz = 10000000;
        frame.samples = {0, 1000, -2000, 32767, -32768, 100000, -200000};

        beamedge::client::EbfRecordInfo info;
        const QByteArray record = beamedge::client::makeEbfRecord(frame, 16, &info);
        QCOMPARE(info.minSample, -200000);
        QCOMPARE(info.maxSample, 100000);
        QVERIFY(info.scale > 0.0f);

        QJsonObject metadata;
        metadata["server"] = "127.0.0.1:18080";
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(beamedge::client::makeEbfFileHeader(metadata, 16));
        file.write(record);
        file.write(beamedge::client::makeEbfFooter(1, record.size() - beamedge::client::EBF_RECORD_HEADER_SIZE,
                                                1000, info.minSample, info.maxSample, info.scale));
        file.close();

        beamedge::client::EbfReader reader;
        QString error;
        QVERIFY2(reader.open(path, &error), qPrintable(error));
        QCOMPARE(reader.version(), quint16(1));
        QCOMPARE(reader.bitsPerSample(), 16);
        QCOMPARE(reader.metadata().value("bits_per_sample").toInt(), 16);
        QCOMPARE(reader.metadata().value("sample_format").toString(),
                 QStringLiteral("int16_symmetric"));
        beamedge::client::BeamFrame read_frame;
        QVERIFY(reader.next(&read_frame, &error) == beamedge::client::EbfReader::Result::Frame);
        QCOMPARE(read_frame.samples.size(), frame.samples.size());
        const double tolerance = static_cast<double>(info.scale) * 0.51;
        for (int i = 0; i < frame.samples.size(); ++i)
        {
            QVERIFY2(std::abs(static_cast<double>(read_frame.samples.at(i) - frame.samples.at(i))) <=
                         tolerance + 1.0,
                     qPrintable(QStringLiteral("sample %1: %2 vs %3 (scale %4)")
                                    .arg(i)
                                    .arg(read_frame.samples.at(i))
                                    .arg(frame.samples.at(i))
                                    .arg(info.scale)));
        }
        QVERIFY(reader.next(&read_frame, &error) == beamedge::client::EbfReader::Result::End);
        QVERIFY(reader.statistics().hasFooter);
        QVERIFY(reader.statistics().hasQuantizationStats);
        QCOMPARE(reader.statistics().minSample, -200000);
        QCOMPARE(reader.statistics().maxSample, 100000);
    }

    void audioCalibrationConversion()
    {
        const double gain = 92.92;
        const double sensitivity_db = -42.0;
        const double sensitivity_linear = std::pow(10.0, sensitivity_db / 20.0);
        const double full_scale_voltage =
            beamedge::client::kAudioFullScalePressurePeakPa * gain * sensitivity_linear;

        const double pressure =
            beamedge::client::SoundPressurePaFromAdcVoltage(1.0, gain, sensitivity_db);
        QVERIFY(std::abs(pressure - 1.0 / (gain * sensitivity_linear)) < 1e-12);
        QVERIFY(std::abs(beamedge::client::AudioPcmFromAdcVoltage(
                             full_scale_voltage, gain, sensitivity_db) - 1.0) < 1e-9);
        QVERIFY(std::abs(beamedge::client::AudioPcmFromAdcVoltage(
                             -full_scale_voltage, gain, sensitivity_db) + 1.0) < 1e-9);
        QCOMPARE(beamedge::client::AudioPcmFromAdcVoltage(
                     full_scale_voltage * 2.0, gain, sensitivity_db), 1.0);
        QCOMPARE(beamedge::client::AudioPcmFromAdcVoltage(
                     -full_scale_voltage * 2.0, gain, sensitivity_db), -1.0);

        QVector<float> samples;
        samples << static_cast<float>(gain * sensitivity_linear) << -static_cast<float>(gain * sensitivity_linear);
        /* AC RMS = 1 Pa = 93.9794 dB SPL. */
        const double spl = beamedge::client::EstimateSplDbFromVoltageSamples(
            samples, gain, sensitivity_db);
        QVERIFY(std::abs(spl - 20.0 * std::log10(1.0 / 20e-6)) < 1e-6);

        QVERIFY(std::abs(beamedge::client::AudioPcmFromAdcVoltage(1.0, 0.0, 0.0)) < 1e-12);
        QVERIFY(!std::isfinite(beamedge::client::EstimateSplDbFromVoltageSamples(
            QVector<float>{0.0f, 0.0f}, gain, sensitivity_db)));
    }

    void beamformerMetadataCompatibility()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const QString ebf_path = dir.filePath(QStringLiteral("meta"));
        beamedge::client::RecordingWriter ebf_writer;
        QJsonObject ebf_metadata;
        ebf_metadata["sample_rate_millihz"] = 10000000;
        ebf_metadata["beamformer"] = "dcrcb";
        QVERIFY2(ebf_writer.start(ebf_path, ebf_metadata, 8), qPrintable(ebf_writer.lastError()));
        beamedge::client::BeamFrame frame;
        frame.sampleRateMilliHz = 10000000;
        frame.samples = {32768};
        ebf_writer.enqueue(frame);
        ebf_writer.requestStop();
        ebf_writer.wait();
        QVERIFY2(ebf_writer.lastError().isEmpty(), qPrintable(ebf_writer.lastError()));

        beamedge::client::EbfReader ebf_reader;
        QString error;
        QVERIFY2(ebf_reader.open(ebf_path + QStringLiteral(".ebf"), &error), qPrintable(error));
        QCOMPARE(ebf_reader.metadata().value("beamformer").toString(), QStringLiteral("dcrcb"));

        const QString scan_path = dir.filePath(QStringLiteral("meta_scan"));
        beamedge::client::ScanRecordingWriter scan_writer;
        QJsonObject scan_metadata;
        scan_metadata["server"] = "127.0.0.1:18080";
        scan_metadata["beamformer"] = "no_bf";
        scan_metadata["no_bf_channel"] = "A1";
        QVERIFY2(scan_writer.start(scan_path, scan_metadata, 8), qPrintable(scan_writer.lastError()));
        scan_writer.requestStop();
        scan_writer.wait();
        QVERIFY2(scan_writer.lastError().isEmpty(), qPrintable(scan_writer.lastError()));

        beamedge::client::ScanReader scan_reader;
        QVERIFY2(scan_reader.open(scan_path + QStringLiteral(".escn"), &error), qPrintable(error));
        QCOMPARE(scan_reader.metadata().value("beamformer").toString(), QStringLiteral("no_bf"));
        QCOMPARE(scan_reader.metadata().value("no_bf_channel").toString(), QStringLiteral("A1"));

        /* Legacy files without the beamformer field remain readable. */
        const QString legacy_ebf_path = dir.filePath(QStringLiteral("legacy.ebf"));
        QJsonObject legacy_metadata;
        legacy_metadata["server"] = "127.0.0.1:18080";
        QFile legacy_ebf(legacy_ebf_path);
        QVERIFY(legacy_ebf.open(QIODevice::WriteOnly));
        legacy_ebf.write(beamedge::client::makeEbfFileHeader(legacy_metadata, 32));
        legacy_ebf.close();
        beamedge::client::EbfReader legacy_ebf_reader;
        QVERIFY2(legacy_ebf_reader.open(legacy_ebf_path, &error), qPrintable(error));
        QVERIFY(legacy_ebf_reader.metadata().value("beamformer").toString().isEmpty());

        const QString legacy_scan_path = dir.filePath(QStringLiteral("legacy.escn"));
        QFile legacy_scan(legacy_scan_path);
        QVERIFY(legacy_scan.open(QIODevice::WriteOnly));
        legacy_scan.write(beamedge::client::makeScanFileHeader(legacy_metadata));
        legacy_scan.close();
        beamedge::client::ScanReader legacy_scan_reader;
        QVERIFY2(legacy_scan_reader.open(legacy_scan_path, &error), qPrintable(error));
        QVERIFY(legacy_scan_reader.metadata().value("beamformer").toString().isEmpty());
    }

};

QTEST_MAIN(ClientCoreTest)
#include "client_tests.moc"
