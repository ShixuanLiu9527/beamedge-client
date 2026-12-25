#include "ui/dialogs/about_dialog.h"

#include <QDialogButtonBox>
#include <QTextBrowser>
#include <QVBoxLayout>
#include <QCoreApplication>
#include "app_version.h"
#include "core/app_config.h"
#include "core/file_logger.h"
#include "ui/i18n.h"

beamedge::client::AboutDialog::AboutDialog(QWidget *parent)
    : QDialog(parent)
{
    this->setWindowTitle(I18N("关于与第三方许可证"));
    this->resize(780, 600);

    auto *layout = new QVBoxLayout(this);
    auto *browser = new QTextBrowser(this);
    browser->setOpenExternalLinks(true);
    const QString config_path = beamedge::client::appConfigFilePath().toHtmlEscaped();
    const QString log_path = beamedge::client::logFilePath().toHtmlEscaped();

    const QString html = QStringLiteral(
        "<style>"
        "body { font-family: 'Segoe UI', 'Microsoft YaHei UI', sans-serif; }"
        "h2 { margin-top: 4px; }"
        "h3 { margin-top: 18px; }"
        "table { border-collapse: collapse; width: 100%; }"
        "td, th { border: 1px solid #9a9a9a; padding: 5px 8px; text-align: left; }"
        "a { color: #4a4a4a; }"
        "code { font-family: Consolas, monospace; }"
        "</style>"
        "<h2>BeamEdge Client %1</h2>"
        "<p>Qt %2 &nbsp;|&nbsp; Build %3</p>"
        "<p>Config: <code>%4</code><br/>Log: <code>%5</code></p>"
        "<h3>%6</h3>"
        "<table>"
        "<tr><th>Component</th><th>License</th><th>Link</th></tr>"
        "<tr><td>BeamEdge Client</td><td>MIT</td>"
        "<td><a href=\"https://github.com/ShixuanLiu9527/beamedge-client/blob/main/LICENSE\">LICENSE</a></td></tr>"
        "<tr><td>Qt 6</td><td>LGPLv3 / GPLv3 / Commercial</td>"
        "<td><a href=\"https://www.qt.io/licensing/open-source-lgpl-obligations\">Qt licensing</a></td></tr>"
        "<tr><td>FFTW 3 (vendored, static)</td><td>GPLv2 or later</td>"
        "<td><a href=\"https://www.fftw.org/fftw3_doc/License-and-Copyright.html\">FFTW license</a></td></tr>"
        "<tr><td>MinGW-w64 runtime</td><td>Permissive with GCC runtime exception</td>"
        "<td><a href=\"https://www.mingw-w64.org/\">MinGW-w64</a></td></tr>"
        "<tr><td>Inno Setup (installer)</td><td>Inno Setup License</td>"
        "<td><a href=\"https://jrsoftware.org/isinfo.php\">Inno Setup</a></td></tr>"
        "</table>"
        "<p><b>FFTW notice:</b> FFTW is distributed under GPLv2 or later. "
        "This build links FFTW statically; redistribution must comply with the GPL "
        "or use a commercial FFTW license.</p>"
        "<p><b>Qt notice:</b> Qt libraries are shipped as dynamic DLLs and are used "
        "under the LGPLv3 open-source terms. Qt source and license texts are available "
        "from <a href=\"https://www.qt.io/\">qt.io</a>.</p>"
        "<p>%7</p>")
        .arg(QCoreApplication::applicationVersion(),
             QString::fromLatin1(qVersion()),
             QString::fromLatin1(__DATE__),
             config_path,
             log_path,
             I18N("第三方组件"),
             I18N("此页面仅作信息展示; 再分发前请核对各组件的许可证要求."));
    browser->setHtml(html);
    layout->addWidget(browser);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}
