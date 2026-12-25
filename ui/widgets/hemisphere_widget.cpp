#include "ui/widgets/hemisphere_widget.h"

#include <algorithm>
#include <cmath>
#include <array>
#include <limits>
#include <vector>
#include <QFontMetrics>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QWheelEvent>
#include "ui/i18n.h"
#include "ui/widgets/watermark.h"

namespace
{
    constexpr double PI = 3.14159265358979323846;
    constexpr double kGridStepDeg = 1.0;
    constexpr int kGridRows = 91;
    constexpr int kGridCols = 360;
    constexpr int kGridStride = kGridCols + 1;
    constexpr int kInterpNeighbors = 16;
    constexpr int kLocalTpsNeighbors = 16;
    constexpr int kLocalTpsMaxPoints = 2048;
    constexpr int kLocalTpsMinPoints = 8;
    constexpr int kRawInterpNeighbors = 3;
    constexpr int kViridisLutSize = 512;
    constexpr double kInterpSigmaFactor = 0.55;
    constexpr double kPressureReferencePa = 20e-6;

    double PressureFromSpl(double splDb)
    {
        return kPressureReferencePa * std::pow(10.0, splDb / 20.0);
    }

    bool SolveLinearSystem(std::vector<double> *matrix,
                           std::vector<double> *rhs,
                           int size)
    {
        for (int col = 0; col < size; ++col)
        {
            int pivot = col;
            double pivot_abs = std::abs((*matrix)[static_cast<size_t>(col) * size + col]);
            for (int row = col + 1; row < size; ++row)
            {
                const double value = std::abs((*matrix)[static_cast<size_t>(row) * size + col]);
                if (value > pivot_abs)
                {
                    pivot_abs = value;
                    pivot = row;
                }
            }
            if (!(pivot_abs > 1e-12))
                return false;
            if (pivot != col)
            {
                for (int c = 0; c < size; ++c)
                {
                    std::swap((*matrix)[static_cast<size_t>(col) * size + c],
                              (*matrix)[static_cast<size_t>(pivot) * size + c]);
                }
                std::swap((*rhs)[static_cast<size_t>(col)],
                          (*rhs)[static_cast<size_t>(pivot)]);
            }
            const double diagonal = (*matrix)[static_cast<size_t>(col) * size + col];
            for (int row = col + 1; row < size; ++row)
            {
                const double factor =
                    (*matrix)[static_cast<size_t>(row) * size + col] / diagonal;
                if (std::abs(factor) < 1e-18)
                    continue;
                (*matrix)[static_cast<size_t>(row) * size + col] = 0.0;
                for (int c = col + 1; c < size; ++c)
                {
                    (*matrix)[static_cast<size_t>(row) * size + c] -=
                        factor * (*matrix)[static_cast<size_t>(col) * size + c];
                }
                (*rhs)[static_cast<size_t>(row)] -=
                    factor * (*rhs)[static_cast<size_t>(col)];
            }
        }
        for (int row = size - 1; row >= 0; --row)
        {
            double value = (*rhs)[static_cast<size_t>(row)];
            for (int c = row + 1; c < size; ++c)
                value -= (*matrix)[static_cast<size_t>(row) * size + c] *
                         (*rhs)[static_cast<size_t>(c)];
            const double diagonal = (*matrix)[static_cast<size_t>(row) * size + row];
            if (!(std::abs(diagonal) > 1e-18))
                return false;
            (*rhs)[static_cast<size_t>(row)] = value / diagonal;
        }
        return true;
    }
    const QColor kBackground(26, 26, 26);
    const QColor kCircle(20, 20, 20);
    const QColor kGrid(92, 92, 92);
    const QColor kAxis(200, 200, 200);
    const QColor kWarning(255, 180, 60);
    const QColor kBeam(240, 240, 240);
    const QColor kMax(255, 90, 90);

    QColor Viridis(double t)
    {
        struct Stop
        {
            double t;
            int r;
            int g;
            int b;
        };
        static const std::array<Stop, 5> stops = {{
            {0.00, 68, 1, 84},
            {0.25, 59, 82, 139},
            {0.50, 33, 145, 140},
            {0.75, 94, 201, 98},
            {1.00, 253, 231, 37},
        }};
        t = std::max(0.0, std::min(1.0, t));
        for (size_t i = 1; i < stops.size(); i++)
        {
            if (t <= stops[i].t)
            {
                const Stop &a = stops[i - 1];
                const Stop &b = stops[i];
                const double ratio = (t - a.t) / std::max(1e-9, b.t - a.t);
                return QColor(static_cast<int>(a.r + (b.r - a.r) * ratio),
                              static_cast<int>(a.g + (b.g - a.g) * ratio),
                              static_cast<int>(a.b + (b.b - a.b) * ratio));
            }
        }
        return QColor(stops.back().r, stops.back().g, stops.back().b);
    }

    const std::array<QRgb, kViridisLutSize> &ViridisLut()
    {
        static const std::array<QRgb, kViridisLutSize> lut = []()
        {
            std::array<QRgb, kViridisLutSize> table{};
            for (int i = 0; i < kViridisLutSize; ++i)
            {
                const QColor color = Viridis(static_cast<double>(i) /
                                             static_cast<double>(kViridisLutSize - 1));
                table[i] = qRgba(color.red(), color.green(), color.blue(), 255);
            }
            return table;
        }();
        return lut;
    }

    QPainterPath RoundedPolygon(const QPolygonF &polygon, double radius)
    {
        QPainterPath path;
        if (polygon.size() < 3 || radius <= 0.0)
        {
            path.addPolygon(polygon);
            return path;
        }
        for (int i = 0; i < polygon.size(); ++i)
        {
            const QPointF previous = polygon[(i + polygon.size() - 1) % polygon.size()];
            const QPointF current = polygon[i];
            const QPointF next = polygon[(i + 1) % polygon.size()];
            QPointF in = previous - current;
            QPointF out = next - current;
            const double in_length = std::hypot(in.x(), in.y());
            const double out_length = std::hypot(out.x(), out.y());
            if (in_length < 1e-6 || out_length < 1e-6)
            {
                if (i == 0)
                    path.moveTo(current);
                else
                    path.lineTo(current);
                continue;
            }
            in /= in_length;
            out /= out_length;
            const double corner = std::min(radius, std::min(in_length, out_length) * 0.45);
            const QPointF start = current + in * corner;
            const QPointF end = current + out * corner;
            if (i == 0)
                path.moveTo(start);
            else
                path.lineTo(start);
            path.quadTo(current, end);
        }
        path.closeSubpath();
        return path;
    }
}

beamedge::client::HemisphereWidget::HemisphereWidget(QWidget *parent)
    : QWidget(parent)
{
    this->setMouseTracking(true);
    this->setMinimumSize(430, 380);
    this->setAutoFillBackground(false);
}

void beamedge::client::HemisphereWidget::setScanFrame(const ScanFrame &frame)
{
    const bool grid_changed = !this->hasFrame_ ||
                              frame.pointsHalf != this->frame_.pointsHalf ||
                              std::abs(frame.altMinDeg - this->frame_.altMinDeg) > 1e-9;
    this->frame_ = frame;
    this->hasFrame_ = true;
    if (grid_changed)
    {
        this->grid_ = fibonacciGrid(frame.pointsHalf, frame.altMinDeg);
        this->interpolationDirty_ = true;
        this->hoverValid_ = false;
    }
    this->mismatch_ = this->grid_.isEmpty() || this->grid_.size() != frame.values.size() ||
                      frame.dataPoints != static_cast<quint32>(frame.values.size());
    this->updateColorScale();
    this->imageDirty_ = true;
    this->update();
}

void beamedge::client::HemisphereWidget::setDisplayMode(DisplayMode mode)
{
    if (this->mode_ == mode)
        return;
    this->mode_ = mode;
    this->imageDirty_ = true;
    this->update();
}

void beamedge::client::HemisphereWidget::clear()
{
    this->frame_ = ScanFrame();
    this->grid_.clear();
    this->image_ = QImage();
    this->colorGrid_.clear();
    this->interpIndices_.clear();
    this->interpWeights_.clear();
    this->interpNeighborCount_ = 0;
    this->interpolationDirty_ = true;
    this->peakAltDeg_ = 0.0;
    this->peakAzDeg_ = 0.0;
    this->hasPeak_ = false;
    this->imagePixels_.clear();
    this->imagePlanValid_ = false;
    this->surfaceImage_ = QImage();
    this->sceneDecorLayer_ = QPixmap();
    this->surfacePixels_.clear();
    this->surfacePlanValid_ = false;
    this->hasFrame_ = false;
    this->mismatch_ = false;
    this->hoverValid_ = false;
    this->imageDirty_ = true;
    this->update();
}

void beamedge::client::HemisphereWidget::setBeamDirection(double altDeg, double azDeg)
{
    this->beamAltDeg_ = altDeg;
    this->beamAzDeg_ = azDeg;
    this->hasBeam_ = true;
    this->update();
}

void beamedge::client::HemisphereWidget::setColorScaleLocked(bool locked, double minDb, double maxDb)
{
    this->scaleLocked_ = locked;
    if (locked)
    {
        this->scaleMinDb_ = minDb;
        this->scaleMaxDb_ = maxDb > minDb ? maxDb : minDb + 1.0;
    }
    this->updateColorScale();
    this->imageDirty_ = true;
    this->update();
}

void beamedge::client::HemisphereWidget::setResolution(int resolution)
{
    const int bounded = std::max(64, std::min(resolution, 1024));
    if (bounded == this->resolution_)
        return;
    this->resolution_ = bounded;
    this->imagePlanValid_ = false;
    this->imageDirty_ = true;
    this->update();
}

void beamedge::client::HemisphereWidget::setThreeDEnabled(bool enabled)
{
    if (this->threeD_ == enabled)
        return;
    this->threeD_ = enabled;
    this->hoverValid_ = false;
    this->imageDirty_ = true;
    this->setCursor(enabled ? Qt::OpenHandCursor : Qt::ArrowCursor);
    this->update();
}

void beamedge::client::HemisphereWidget::setShowRawData(bool enabled)
{
    if (this->showRawData_ == enabled)
        return;
    this->showRawData_ = enabled;
    this->interpolationDirty_ = true;
    this->imagePlanValid_ = false;
    this->surfacePlanValid_ = false;
    this->imageDirty_ = true;
    this->hoverValid_ = false;
    this->update();
}

void beamedge::client::HemisphereWidget::drawRawData(QPainter &painter, const QRect &circle) const
{
    if (!this->showRawData_ || !this->hasFrame_ || this->mismatch_ ||
        this->grid_.isEmpty() || this->grid_.size() != this->frame_.values.size() ||
        circle.width() <= 0)
        return;

    const double radius = circle.width() / 2.0;
    const double cx = circle.center().x();
    const double cy = circle.center().y();
    const int count = std::min(this->grid_.size(), this->frame_.values.size());

    painter.save();
    painter.setClipRect(circle);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QColor(20, 20, 20, 220), 1.0));
    painter.setBrush(QColor(245, 245, 245));
    for (int i = 0; i < count; ++i)
    {
        const GridPoint &point = this->grid_[i];
        const double r = 1.0 - point.alt / 90.0;
        const double az = point.az * PI / 180.0;
        const QPointF position(cx + r * std::sin(az) * radius,
                               cy - r * std::cos(az) * radius);
        painter.drawEllipse(position, 2.5, 2.5);
    }
    painter.restore();
}

void beamedge::client::HemisphereWidget::updateColorScale()
{
    if (this->scaleLocked_)
        return;
    if (!this->hasFrame_)
    {
        this->scaleMinDb_ = 0.0;
        this->scaleMaxDb_ = 1.0;
        return;
    }
    this->scaleMinDb_ = this->frame_.minPowerDb;
    this->scaleMaxDb_ = this->frame_.maxPowerDb;
    if (this->scaleMaxDb_ <= this->scaleMinDb_)
    {
        this->scaleMinDb_ -= 0.5;
        this->scaleMaxDb_ += 0.5;
    }
}

QRect beamedge::client::HemisphereWidget::circleRect() const
{
    constexpr int left_margin = 20;
    constexpr int right_reserve = 126;
    constexpr int top_margin = 58;
    const int content_width = std::max(120, this->width() - left_margin - right_reserve);
    const int content_height = std::max(120, this->height() - top_margin - 34);
    const int side = std::max(100, std::min(content_width, content_height));
    const int x = left_margin + (content_width - side) / 2;
    const int y = top_margin + (content_height - side) / 2;
    return QRect(x, y, side, side);
}

QRectF beamedge::client::HemisphereWidget::colorBarRect() const
{
    if (this->threeD_)
        return QRectF(this->width() - 96, 58, 20.0, std::max(120, this->height() - 104));
    const QRect circle = this->circleRect();
    return QRectF(this->width() - 96, circle.top(), 20.0, circle.height());
}

bool beamedge::client::HemisphereWidget::pointToWidget(const GridPoint &point, QPointF *target) const
{
    if (target == nullptr)
        return false;
    const QRect circle = this->circleRect();
    const double radius = circle.width() / 2.0;
    const double r = 1.0 - point.alt / 90.0;
    const double az = point.az * PI / 180.0;
    target->setX(circle.center().x() + r * std::sin(az) * radius);
    target->setY(circle.center().y() - r * std::cos(az) * radius);
    return true;
}

QColor beamedge::client::HemisphereWidget::colorFor(double normalized) const
{
    const auto &lut = ViridisLut();
    const double clamped = std::max(0.0, std::min(1.0, normalized));
    const int index = std::min(kViridisLutSize - 1,
                               std::max(0, static_cast<int>(clamped * (kViridisLutSize - 1) + 0.5)));
    return QColor::fromRgba(lut[static_cast<size_t>(index)]);
}

void beamedge::client::HemisphereWidget::rebuildInterpolationPlan()
{
    this->interpIndices_.clear();
    this->interpWeights_.clear();
    this->interpNeighborCount_ = 0;
    this->interpolationDirty_ = false;

    const int point_count = this->grid_.size();
    if (point_count <= 0)
        return;

    std::vector<double> px(static_cast<size_t>(point_count));
    std::vector<double> py(static_cast<size_t>(point_count));
    std::vector<double> pz(static_cast<size_t>(point_count));
    for (int i = 0; i < point_count; ++i)
    {
        const double alt = this->grid_[i].alt * PI / 180.0;
        const double az = this->grid_[i].az * PI / 180.0;
        px[static_cast<size_t>(i)] = std::cos(alt) * std::sin(az);
        py[static_cast<size_t>(i)] = std::cos(alt) * std::cos(az);
        pz[static_cast<size_t>(i)] = std::sin(alt);
    }

    const int node_count = kGridRows * kGridCols;
    const int start_row = std::max(
        0, std::min(kGridRows - 1,
                    static_cast<int>(std::floor(this->frame_.altMinDeg / kGridStepDeg))));
    if (this->showRawData_)
    {
        /* Raw data mode: light inverse-distance interpolation from the nearest
         * samples, evaluated over the full circle (including below alt_min) so
         * the raw sampling grid remains visible. */
        const int neighbors = std::min(point_count, kRawInterpNeighbors);
        QVector<int> indices(static_cast<qsizetype>(node_count) * neighbors);
        QVector<float> weights(static_cast<qsizetype>(node_count) * neighbors);
        std::array<double, kRawInterpNeighbors> best_dot{};
        std::array<int, kRawInterpNeighbors> best_index{};
        for (int row = 0; row < kGridRows; ++row)
        {
            const double alt_rad = static_cast<double>(row) * kGridStepDeg * PI / 180.0;
            const double sin_alt = std::sin(alt_rad);
            const double cos_alt = std::cos(alt_rad);
            for (int col = 0; col < kGridCols; ++col)
            {
                const double az_rad = static_cast<double>(col) * kGridStepDeg * PI / 180.0;
                const double qx = cos_alt * std::sin(az_rad);
                const double qy = cos_alt * std::cos(az_rad);
                const double qz = sin_alt;
                best_dot.fill(-2.0);
                best_index.fill(-1);
                for (int i = 0; i < point_count; ++i)
                {
                    const double dot = qx * px[static_cast<size_t>(i)] +
                                       qy * py[static_cast<size_t>(i)] +
                                       qz * pz[static_cast<size_t>(i)];
                    if (dot <= best_dot[neighbors - 1])
                        continue;
                    int position = neighbors - 1;
                    while (position > 0 && dot > best_dot[position - 1])
                    {
                        best_dot[position] = best_dot[position - 1];
                        best_index[position] = best_index[position - 1];
                        --position;
                    }
                    best_dot[position] = dot;
                    best_index[position] = i;
                }
                double weight_sum = 0.0;
                std::array<double, kRawInterpNeighbors> local{};
                for (int j = 0; j < neighbors; ++j)
                {
                    const double d2 = std::max(1e-12, 2.0 * (1.0 - best_dot[j]));
                    local[static_cast<size_t>(j)] = 1.0 / d2;
                    weight_sum += local[static_cast<size_t>(j)];
                }
                if (!(weight_sum > 0.0))
                {
                    local[0] = 1.0;
                    weight_sum = 1.0;
                }
                const qsizetype base = static_cast<qsizetype>(row * kGridCols + col) * neighbors;
                for (int j = 0; j < neighbors; ++j)
                {
                    indices[base + j] = best_index[j];
                    weights[base + j] = static_cast<float>(local[static_cast<size_t>(j)] / weight_sum);
                }
            }
        }
        this->interpIndices_ = std::move(indices);
        this->interpWeights_ = std::move(weights);
        this->interpNeighborCount_ = neighbors;
        return;
    }
    if (point_count >= kLocalTpsMinPoints && point_count <= kLocalTpsMaxPoints)
    {
        /* Local spherical thin-plate spline interpolation: each display node is
         * interpolated through its nearest samples. The resulting linear weights
         * are precomputed once per scan grid and reused at every frame. */
        const int neighbors = std::min(point_count, kLocalTpsNeighbors);
        const int system_size = neighbors + 4;
        QVector<int> indices(static_cast<qsizetype>(node_count) * neighbors);
        QVector<float> weights(static_cast<qsizetype>(node_count) * neighbors);
        std::array<double, kLocalTpsNeighbors> best_dot{};
        std::array<int, kLocalTpsNeighbors> best_index{};
        std::vector<double> matrix(static_cast<size_t>(system_size) * system_size);
        std::vector<double> rhs(static_cast<size_t>(system_size));
        bool valid = true;
        for (int row = start_row; row < kGridRows && valid; ++row)
        {
            const double alt_rad = static_cast<double>(row) * kGridStepDeg * PI / 180.0;
            const double sin_alt = std::sin(alt_rad);
            const double cos_alt = std::cos(alt_rad);
            for (int col = 0; col < kGridCols; ++col)
            {
                const double az_rad = static_cast<double>(col) * kGridStepDeg * PI / 180.0;
                const double qx = cos_alt * std::sin(az_rad);
                const double qy = cos_alt * std::cos(az_rad);
                const double qz = sin_alt;
                best_dot.fill(-2.0);
                best_index.fill(-1);
                for (int i = 0; i < point_count; ++i)
                {
                    const double dot = qx * px[static_cast<size_t>(i)] +
                                       qy * py[static_cast<size_t>(i)] +
                                       qz * pz[static_cast<size_t>(i)];
                    if (dot <= best_dot[neighbors - 1])
                        continue;
                    int position = neighbors - 1;
                    while (position > 0 && dot > best_dot[position - 1])
                    {
                        best_dot[position] = best_dot[position - 1];
                        best_index[position] = best_index[position - 1];
                        --position;
                    }
                    best_dot[position] = dot;
                    best_index[position] = i;
                }

                std::fill(matrix.begin(), matrix.end(), 0.0);
                for (int i = 0; i < neighbors; ++i)
                {
                    const int sample_i = best_index[i];
                    const double xi = px[static_cast<size_t>(sample_i)];
                    const double yi = py[static_cast<size_t>(sample_i)];
                    const double zi = pz[static_cast<size_t>(sample_i)];
                    for (int j = 0; j <= i; ++j)
                    {
                        const int sample_j = best_index[j];
                        const double dx = xi - px[static_cast<size_t>(sample_j)];
                        const double dy = yi - py[static_cast<size_t>(sample_j)];
                        const double dz = zi - pz[static_cast<size_t>(sample_j)];
                        const double r2 = dx * dx + dy * dy + dz * dz;
                        const double phi = r2 > 1e-16 ? 0.5 * r2 * std::log(r2) : 0.0;
                        matrix[static_cast<size_t>(i) * system_size + j] = phi;
                        matrix[static_cast<size_t>(j) * system_size + i] = phi;
                    }
                    matrix[static_cast<size_t>(i) * system_size + i] += 1e-9;
                    matrix[static_cast<size_t>(i) * system_size + neighbors + 0] = 1.0;
                    matrix[static_cast<size_t>(i) * system_size + neighbors + 1] = xi;
                    matrix[static_cast<size_t>(i) * system_size + neighbors + 2] = yi;
                    matrix[static_cast<size_t>(i) * system_size + neighbors + 3] = zi;
                    matrix[static_cast<size_t>(neighbors + 0) * system_size + i] = 1.0;
                    matrix[static_cast<size_t>(neighbors + 1) * system_size + i] = xi;
                    matrix[static_cast<size_t>(neighbors + 2) * system_size + i] = yi;
                    matrix[static_cast<size_t>(neighbors + 3) * system_size + i] = zi;

                    const double dx = qx - xi;
                    const double dy = qy - yi;
                    const double dz = qz - zi;
                    const double r2 = dx * dx + dy * dy + dz * dz;
                    rhs[static_cast<size_t>(i)] =
                        r2 > 1e-16 ? 0.5 * r2 * std::log(r2) : 0.0;
                }
                rhs[static_cast<size_t>(neighbors + 0)] = 1.0;
                rhs[static_cast<size_t>(neighbors + 1)] = qx;
                rhs[static_cast<size_t>(neighbors + 2)] = qy;
                rhs[static_cast<size_t>(neighbors + 3)] = qz;
                if (!SolveLinearSystem(&matrix, &rhs, system_size))
                {
                    valid = false;
                    break;
                }
                const qsizetype base =
                    static_cast<qsizetype>(row * kGridCols + col) * neighbors;
                for (int i = 0; i < neighbors; ++i)
                {
                    const double weight = rhs[static_cast<size_t>(i)];
                    if (!std::isfinite(weight))
                    {
                        valid = false;
                        break;
                    }
                    indices[base + i] = best_index[i];
                    weights[base + i] = static_cast<float>(weight);
                }
                if (!valid)
                    break;
            }
        }
        if (valid)
        {
            this->interpIndices_ = std::move(indices);
            this->interpWeights_ = std::move(weights);
            this->interpNeighborCount_ = neighbors;
            return;
        }
    }

    /* Gaussian normalized-convolution fallback for very small or very dense grids. */
    const int neighbors = std::min(point_count, kInterpNeighbors);
    const double alt_min_rad = std::max(0.0, std::min(PI / 2.0 - 1e-6,
                                                      this->frame_.altMinDeg * PI / 180.0));
    const double coverage_area = std::max(1e-6, 2.0 * PI * (1.0 - std::sin(alt_min_rad)));
    const double spacing = std::sqrt(2.0 * coverage_area /
                                     (std::sqrt(3.0) * static_cast<double>(point_count)));
    const double sigma = std::max(1e-4, kInterpSigmaFactor * spacing);
    const double kappa = 1.0 / (sigma * sigma);

    this->interpIndices_.resize(node_count * neighbors);
    this->interpWeights_.resize(node_count * neighbors);
    this->interpNeighborCount_ = neighbors;

    std::array<double, kInterpNeighbors> best_dot{};
    std::array<int, kInterpNeighbors> best_index{};
    for (int row = start_row; row < kGridRows; ++row)
    {
        const double alt_rad = static_cast<double>(row) * kGridStepDeg * PI / 180.0;
        const double sin_alt = std::sin(alt_rad);
        const double cos_alt = std::cos(alt_rad);
        for (int col = 0; col < kGridCols; ++col)
        {
            const double az_rad = static_cast<double>(col) * kGridStepDeg * PI / 180.0;
            const double qx = cos_alt * std::sin(az_rad);
            const double qy = cos_alt * std::cos(az_rad);
            const double qz = sin_alt;
            best_dot.fill(-2.0);
            best_index.fill(-1);
            for (int i = 0; i < point_count; ++i)
            {
                const double dot = qx * px[static_cast<size_t>(i)] +
                                   qy * py[static_cast<size_t>(i)] +
                                   qz * pz[static_cast<size_t>(i)];
                if (dot <= best_dot[neighbors - 1])
                    continue;
                int position = neighbors - 1;
                while (position > 0 && dot > best_dot[position - 1])
                {
                    best_dot[position] = best_dot[position - 1];
                    best_index[position] = best_index[position - 1];
                    --position;
                }
                best_dot[position] = dot;
                best_index[position] = i;
            }
            double weight_sum = 0.0;
            std::array<double, kInterpNeighbors> weights{};
            for (int j = 0; j < neighbors; ++j)
            {
                const double exponent = kappa * (best_dot[j] - 1.0);
                const double weight = exponent > -700.0 ? std::exp(exponent) : 0.0;
                weights[j] = weight;
                weight_sum += weight;
            }
            if (!(weight_sum > 0.0))
            {
                weights[0] = 1.0;
                weight_sum = 1.0;
            }
            const size_t base = static_cast<size_t>((row * kGridCols + col) * neighbors);
            for (int j = 0; j < neighbors; ++j)
            {
                this->interpIndices_[base + static_cast<size_t>(j)] = best_index[j];
                this->interpWeights_[base + static_cast<size_t>(j)] =
                    static_cast<float>(weights[j] / weight_sum);
            }
        }
    }
}

QVector<double> beamedge::client::HemisphereWidget::buildColorGrid()
{
    if (!this->hasFrame_ || this->mismatch_ || this->grid_.isEmpty())
    {
        this->hasPeak_ = false;
        return QVector<double>();
    }
    const qsizetype node_count = static_cast<qsizetype>(kGridRows) * kGridCols;
    const bool plan_valid =
        this->interpNeighborCount_ > 0 &&
        this->interpIndices_.size() == node_count * this->interpNeighborCount_ &&
        this->interpWeights_.size() == node_count * this->interpNeighborCount_;
    if (this->interpolationDirty_ || !plan_valid)
        this->rebuildInterpolationPlan();
    if (this->interpNeighborCount_ <= 0 ||
        this->interpIndices_.size() != node_count * this->interpNeighborCount_ ||
        this->interpWeights_.size() != node_count * this->interpNeighborCount_)
    {
        this->hasPeak_ = false;
        return QVector<double>();
    }

    const double scale_min = this->scaleMinValue();
    const double scale_max = this->scaleMaxValue();
    const double scale_span = std::max(1e-12, scale_max - scale_min);
    const double frame_min_pressure = PressureFromSpl(this->frame_.minPowerDb);
    const double frame_max_pressure = PressureFromSpl(this->frame_.maxPowerDb);
    QVector<double> color_values;
    color_values.reserve(this->grid_.size());
    for (int i = 0; i < this->frame_.values.size(); ++i)
    {
        const double spl = this->frame_.splDbAt(i);
        const double display = this->mode_ == DisplayMode::SoundPressure
                                   ? PressureFromSpl(spl)
                                   : spl;
        double color_t = 0.0;
        if (this->scaleLocked_)
            color_t = (display - scale_min) / scale_span;
        else if (this->mode_ == DisplayMode::SoundPressure)
            color_t = frame_max_pressure > frame_min_pressure
                          ? (display - frame_min_pressure) / (frame_max_pressure - frame_min_pressure)
                          : 0.0;
        else
            color_t = static_cast<double>(this->frame_.values[i]) / 65535.0;
        color_values.push_back(color_t);
    }

    QVector<double> color_grid(kGridRows * kGridStride, 0.0);
    const double *values = color_values.constData();
    const int neighbors = this->interpNeighborCount_;
    const int *indices = this->interpIndices_.constData();
    const float *weights = this->interpWeights_.constData();
    const int data_start_row = std::max(
        0, std::min(kGridRows - 1,
                    static_cast<int>(std::floor(this->frame_.altMinDeg / kGridStepDeg))));
    const int grid_start_row = this->showRawData_ ? 0 : data_start_row;
    for (int row = grid_start_row; row < kGridRows; ++row)
    {
        const int row_base = row * kGridCols;
        for (int col = 0; col < kGridCols; ++col)
        {
            const qsizetype base = static_cast<qsizetype>(row_base + col) * neighbors;
            double value = 0.0;
            for (int j = 0; j < neighbors; ++j)
                value += static_cast<double>(weights[base + j]) * values[indices[base + j]];
            color_grid[row * kGridStride + col] = value;
        }
        color_grid[row * kGridStride + kGridCols] = color_grid[row * kGridStride];
    }

    double max_value = std::numeric_limits<double>::lowest();
    int max_row = -1;
    int max_col = 0;
    for (int row = data_start_row; row < kGridRows; ++row)
    {
        if (static_cast<double>(row) * kGridStepDeg < this->frame_.altMinDeg - 1e-9)
            continue;
        for (int col = 0; col < kGridCols; ++col)
        {
            const double value = color_grid[row * kGridStride + col];
            if (value > max_value)
            {
                max_value = value;
                max_row = row;
                max_col = col;
            }
        }
    }

    if (max_row >= 0)
    {
        const auto grid_at = [&color_grid](int row, int col)
        {
            row = std::max(0, std::min(kGridRows - 1, row));
            col %= kGridCols;
            if (col < 0)
                col += kGridCols;
            return color_grid[row * kGridStride + col];
        };
        const double center = grid_at(max_row, max_col);
        double alt_delta = 0.0;
        if (max_row > 0 && max_row < kGridRows - 1)
        {
            const double previous = grid_at(max_row - 1, max_col);
            const double next = grid_at(max_row + 1, max_col);
            const double denominator = previous - 2.0 * center + next;
            if (denominator < -1e-12)
                alt_delta = 0.5 * (previous - next) / denominator;
            alt_delta = std::max(-1.0, std::min(1.0, alt_delta));
        }
        double az_delta = 0.0;
        {
            const double previous = grid_at(max_row, max_col - 1);
            const double next = grid_at(max_row, max_col + 1);
            const double denominator = previous - 2.0 * center + next;
            if (denominator < -1e-12)
                az_delta = 0.5 * (previous - next) / denominator;
            az_delta = std::max(-1.0, std::min(1.0, az_delta));
        }
        double peak_alt = (static_cast<double>(max_row) + alt_delta) * kGridStepDeg;
        double peak_az = std::fmod((static_cast<double>(max_col) + az_delta) * kGridStepDeg, 360.0);
        if (peak_az < 0.0)
            peak_az += 360.0;
        peak_alt = std::max(this->frame_.altMinDeg, std::min(90.0, peak_alt));
        this->peakAltDeg_ = peak_alt;
        this->peakAzDeg_ = peak_az;
        this->hasPeak_ = true;
    }
    else
    {
        this->hasPeak_ = false;
    }
    return color_grid;
}

void beamedge::client::HemisphereWidget::buildImagePlan(int resolution, double altMinDeg)
{
    this->imagePixels_.clear();
    this->imagePlanResolution_ = resolution;
    this->imagePlanAltMinDeg_ = altMinDeg;
    this->imagePlanValid_ = true;
    for (int py = 0; py < resolution; ++py)
    {
        const double dy = (static_cast<double>(py) + 0.5) / resolution * 2.0 - 1.0;
        for (int px = 0; px < resolution; ++px)
        {
            const double dx = (static_cast<double>(px) + 0.5) / resolution * 2.0 - 1.0;
            const double radius = std::sqrt(dx * dx + dy * dy);
            if (radius > 1.0)
                continue;
            const double alt = 90.0 * (1.0 - radius);
            if (alt < altMinDeg - 1e-9)
                continue;
            const double row_f = std::max(0.0, std::min(90.0, alt)) / kGridStepDeg;
            int row0 = static_cast<int>(std::floor(row_f));
            row0 = std::max(0, std::min(kGridRows - 1, row0));
            const int row1 = std::min(kGridRows - 1, row0 + 1);
            const double fy = std::max(0.0, std::min(1.0, row_f - row0));
            double az_deg = std::atan2(dx, -dy) * 180.0 / PI;
            if (az_deg < 0.0)
                az_deg += 360.0;
            const double col_f = az_deg / kGridStepDeg;
            const int col0 = static_cast<int>(std::floor(col_f)) % kGridCols;
            const int col1 = (col0 + 1) % kGridCols;
            const double fx = col_f - std::floor(col_f);

            ImagePixel pixel;
            pixel.offset = static_cast<quint32>(py * resolution + px);
            pixel.i00 = row0 * kGridStride + col0;
            pixel.i01 = row0 * kGridStride + col1;
            pixel.i10 = row1 * kGridStride + col0;
            pixel.i11 = row1 * kGridStride + col1;
            pixel.fx = static_cast<float>(fx);
            pixel.fy = static_cast<float>(fy);
            this->imagePixels_.push_back(pixel);
        }
    }
}

void beamedge::client::HemisphereWidget::ensureBackgroundLayer(bool withCircle)
{
    const double dpr = std::max(1.0, this->devicePixelRatioF());
    if (!this->backgroundLayer_.isNull() &&
        this->backgroundWidth_ == this->width() &&
        this->backgroundHeight_ == this->height() &&
        std::abs(this->backgroundDpr_ - dpr) < 1e-9 &&
        this->backgroundWithCircle_ == withCircle)
        return;
    this->backgroundWidth_ = this->width();
    this->backgroundHeight_ = this->height();
    this->backgroundDpr_ = dpr;
    this->backgroundWithCircle_ = withCircle;
    const QSize pixel_size(std::max(1, static_cast<int>(std::lround(this->width() * dpr))),
                           std::max(1, static_cast<int>(std::lround(this->height() * dpr))));
    this->backgroundLayer_ = QPixmap(pixel_size);
    this->backgroundLayer_.fill(Qt::transparent);
    QPainter painter(&this->backgroundLayer_);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.scale(dpr, dpr);
    QPainterPath background_path;
    background_path.addRoundedRect(QRectF(this->rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
    painter.fillPath(background_path, kBackground);
    if (withCircle)
    {
        painter.setPen(Qt::NoPen);
        painter.setBrush(kCircle);
        painter.drawEllipse(this->circleRect());
    }
    painter.end();
    this->backgroundLayer_.setDevicePixelRatio(dpr);
}

void beamedge::client::HemisphereWidget::ensureStaticLayers()
{
    const double dpr = std::max(1.0, this->devicePixelRatioF());
    const double alt_min = this->hasFrame_ ? this->frame_.altMinDeg : 0.0;
    const QRect circle = this->circleRect();
    if (!this->overlayLayer_.isNull() &&
        this->layerWidth_ == this->width() &&
        this->layerHeight_ == this->height() &&
        std::abs(this->layerDpr_ - dpr) < 1e-9 &&
        std::abs(this->layerAltMin_ - alt_min) < 1e-9)
        return;

    this->layerWidth_ = this->width();
    this->layerHeight_ = this->height();
    this->layerDpr_ = dpr;
    this->layerAltMin_ = alt_min;

    const QSize pixel_size(std::max(1, static_cast<int>(std::lround(circle.width() * dpr))),
                           std::max(1, static_cast<int>(std::lround(circle.height() * dpr))));
    this->overlayLayer_ = QPixmap(pixel_size);
    this->overlayLayer_.fill(Qt::transparent);
    {
        QPainter overlay(&this->overlayLayer_);
        overlay.setRenderHint(QPainter::Antialiasing, true);
        overlay.scale(dpr, dpr);
        overlay.translate(-circle.left(), -circle.top());
        overlay.setPen(QPen(kAxis, 1.2));
        overlay.setBrush(Qt::NoBrush);
        overlay.drawEllipse(circle);
        overlay.setPen(QPen(kGrid, 1));
        for (int alt = 30; alt < 90; alt += 30)
        {
            const double radius = circle.width() / 2.0 * (1.0 - alt / 90.0);
            const QRectF ring(circle.center().x() - radius, circle.center().y() - radius,
                              radius * 2.0, radius * 2.0);
            overlay.drawEllipse(ring);
        }
        overlay.drawLine(circle.center().x(), circle.top(), circle.center().x(), circle.bottom());
        overlay.drawLine(circle.left(), circle.center().y(), circle.right(), circle.center().y());

        const double alt_min_radius = circle.width() / 2.0 * (1.0 - alt_min / 90.0);
        if (alt_min > 0.01 && alt_min_radius > 1.0)
        {
            overlay.setPen(QPen(kWarning, 1, Qt::DashLine));
            overlay.setBrush(Qt::NoBrush);
            overlay.drawEllipse(QRectF(circle.center().x() - alt_min_radius,
                                       circle.center().y() - alt_min_radius,
                                       alt_min_radius * 2.0,
                                       alt_min_radius * 2.0));
        }

        overlay.setPen(kAxis);
        overlay.drawText(QRect(circle.center().x() - 20, circle.top() + 2, 40, 20), Qt::AlignCenter, "N");
        overlay.drawText(QRect(circle.right() - 22, circle.center().y() - 10, 20, 20), Qt::AlignCenter, "E");
        overlay.drawText(QRect(circle.center().x() - 20, circle.bottom() - 22, 40, 20), Qt::AlignCenter, "S");
        overlay.drawText(QRect(circle.left() + 2, circle.center().y() - 10, 20, 20), Qt::AlignCenter, "W");

        /* XYZ reference in the 2D top view: X right, Y up, Z out of the screen. */
        const QPointF origin = circle.center();
        const double axis_length = circle.width() * 0.22;
        const auto draw2DAxis = [&](const QPointF &tip, const QColor &color, const QString &label)
        {
            overlay.setPen(QPen(color, 1.6));
            overlay.setBrush(Qt::NoBrush);
            overlay.drawLine(origin, tip);
            QPointF direction = tip - origin;
            const double length = std::hypot(direction.x(), direction.y());
            if (length > 1.0)
            {
                direction /= length;
                const QPointF normal(-direction.y(), direction.x());
                QPolygonF arrow;
                arrow << tip << (tip - direction * 7.0 + normal * 3.5)
                      << (tip - direction * 7.0 - normal * 3.5);
                overlay.setPen(Qt::NoPen);
                overlay.setBrush(color);
                overlay.drawPolygon(arrow);
            }
            overlay.setPen(color);
            overlay.setBrush(Qt::NoBrush);
            overlay.drawText(QRectF(tip.x() + 4, tip.y() - 9, 20, 18),
                             Qt::AlignLeft | Qt::AlignVCenter, label);
        };
        const QColor axis_x(255, 120, 110);
        const QColor axis_y(120, 220, 150);
        const QColor axis_z(220, 220, 220);
        draw2DAxis(origin + QPointF(axis_length, 0.0), axis_x, QStringLiteral("X"));
        draw2DAxis(origin + QPointF(0.0, -axis_length), axis_y, QStringLiteral("Y"));
        overlay.setPen(QPen(axis_z, 1.6));
        overlay.setBrush(Qt::NoBrush);
        overlay.drawEllipse(origin, 6.0, 6.0);
        overlay.setBrush(axis_z);
        overlay.setPen(Qt::NoPen);
        overlay.drawEllipse(origin, 2.0, 2.0);
        overlay.setPen(axis_z);
        overlay.drawText(QRectF(origin.x() - 22, origin.y() - 22, 18, 18),
                         Qt::AlignCenter, QStringLiteral("Z"));
    }
    this->overlayLayer_.setDevicePixelRatio(dpr);
}

void beamedge::client::HemisphereWidget::rebuildImage()
{
    if (!this->hasFrame_ || this->mismatch_ || this->grid_.isEmpty())
    {
        this->image_ = QImage();
        this->colorGrid_.clear();
        this->hasPeak_ = false;
        this->imageDirty_ = false;
        return;
    }
    this->colorGrid_ = this->buildColorGrid();
    if (this->colorGrid_.isEmpty())
    {
        this->image_ = QImage();
        this->imageDirty_ = false;
        return;
    }

    const double dpr = std::max(1.0, this->devicePixelRatioF());
    const double image_dpr = std::min(dpr, 1.5);
    const int resolution = std::max(64, std::min(1024, static_cast<int>(
        std::lround(static_cast<double>(this->resolution_) * image_dpr))));
    const double plan_alt_min = this->showRawData_ ? 0.0 : this->frame_.altMinDeg;
    bool plan_changed = false;
    if (!this->imagePlanValid_ || this->imagePlanResolution_ != resolution ||
        std::abs(this->imagePlanAltMinDeg_ - plan_alt_min) > 1e-9)
    {
        this->buildImagePlan(resolution, plan_alt_min);
        plan_changed = true;
    }

    if (this->image_.size() != QSize(resolution, resolution))
    {
        this->image_ = QImage(resolution, resolution, QImage::Format_ARGB32_Premultiplied);
        this->image_.fill(Qt::transparent);
    }
    else if (plan_changed)
    {
        this->image_.fill(Qt::transparent);
    }
    QRgb *pixels = reinterpret_cast<QRgb *>(this->image_.bits());
    const QRgb *lut = ViridisLut().data();
    const double *color_grid = this->colorGrid_.constData();
    for (const ImagePixel &pixel : this->imagePixels_)
    {
        const double fx = static_cast<double>(pixel.fx);
        const double fy = static_cast<double>(pixel.fy);
        const double top = color_grid[pixel.i00] * (1.0 - fx) + color_grid[pixel.i01] * fx;
        const double bottom = color_grid[pixel.i10] * (1.0 - fx) + color_grid[pixel.i11] * fx;
        const double color_t = std::max(0.0, std::min(1.0, top * (1.0 - fy) + bottom * fy));
        const int index = std::min(kViridisLutSize - 1,
                                   std::max(0, static_cast<int>(color_t * (kViridisLutSize - 1) + 0.5)));
        pixels[pixel.offset] = lut[index];
    }
    this->imageDirty_ = false;
}

void beamedge::client::HemisphereWidget::buildSurfacePlan(const QRect &view,
                                                          const QPointF &center,
                                                          double scale,
                                                          double yawDeg,
                                                          double pitchDeg,
                                                          int imageWidth,
                                                          int imageHeight)
{
    this->surfacePixels_.clear();
    this->surfaceImage_ = QImage(imageWidth, imageHeight, QImage::Format_ARGB32_Premultiplied);
    this->surfaceImage_.fill(Qt::transparent);
    this->surfacePlanWidth_ = imageWidth;
    this->surfacePlanHeight_ = imageHeight;
    this->surfacePlanView_ = view;
    this->surfacePlanCenter_ = center;
    this->surfacePlanScale_ = scale;
    this->surfacePlanYawDeg_ = yawDeg;
    this->surfacePlanPitchDeg_ = pitchDeg;
    this->surfacePlanZoom_ = this->viewZoom_;
    this->surfacePlanPan_ = this->viewPan_;
    this->surfacePlanAltMinDeg_ = this->frame_.altMinDeg;
    this->surfacePlanValid_ = true;
    if (scale <= 0.0 || imageWidth <= 0 || imageHeight <= 0 ||
        view.width() <= 0 || view.height() <= 0)
        return;

    const double yaw = yawDeg * PI / 180.0;
    const double pitch = pitchDeg * PI / 180.0;
    const double cy = std::cos(yaw);
    const double sy = std::sin(yaw);
    const double cp = std::cos(pitch);
    const double sp = std::sin(pitch);
    const double step_x = static_cast<double>(view.width()) / static_cast<double>(imageWidth);
    const double step_y = static_cast<double>(view.height()) / static_cast<double>(imageHeight);

    {
        const auto project_ground = [&](double az_deg, double radius)
        {
            const double az = az_deg * PI / 180.0;
            const double x = radius * std::sin(az);
            const double y = radius * std::cos(az);
            const double x1 = x * cy - y * sy;
            const double y1 = x * sy + y * cy;
            return QPointF(center.x() + x1 * scale,
                           center.y() - y1 * sp * scale);
        };
        QPainter plate_painter(&this->surfaceImage_);
        plate_painter.setRenderHint(QPainter::Antialiasing, true);
        plate_painter.scale(static_cast<double>(imageWidth) / static_cast<double>(view.width()),
                            static_cast<double>(imageHeight) / static_cast<double>(view.height()));
        plate_painter.translate(-view.left(), -view.top());
        constexpr double rim_radius = 1.0;
        constexpr double plate_radius = 1.12;
        plate_painter.setPen(Qt::NoPen);
        plate_painter.setBrush(QColor(32, 32, 32, 210));
        for (int az = 0; az < 360; az += 4)
        {
            QPolygonF quad;
            quad << project_ground(az, rim_radius)
                 << project_ground(az + 4, rim_radius)
                 << project_ground(az + 4, plate_radius)
                 << project_ground(az, plate_radius);
            plate_painter.drawPolygon(quad);
        }
        plate_painter.setBrush(Qt::NoBrush);
        plate_painter.setPen(QPen(QColor(105, 105, 105, 130), 1));
        for (int az = 0; az < 360; az += 30)
            plate_painter.drawLine(project_ground(az, rim_radius),
                                   project_ground(az, plate_radius));
        QPolygonF plate;
        for (int az = 0; az <= 360; az += 4)
            plate << project_ground(az, plate_radius);
        plate_painter.drawPolyline(plate);
    }

    for (int iy = 0; iy < imageHeight; ++iy)
    {
        const double logical_y = static_cast<double>(view.top()) +
                                 (static_cast<double>(iy) + 0.5) * step_y;
        const double v = (center.y() - logical_y) / scale;
        for (int ix = 0; ix < imageWidth; ++ix)
        {
            const double logical_x = static_cast<double>(view.left()) +
                                     (static_cast<double>(ix) + 0.5) * step_x;
            const double u = (logical_x - center.x()) / scale;
            const double r2 = u * u + v * v;
            if (r2 >= 1.0)
                continue;
            const double w = std::sqrt(std::max(0.0, 1.0 - r2));
            const double y1 = v * sp - w * cp;
            const double z = v * cp + w * sp;
            if (z < 0.0)
                continue;
            const double x = u * cy + y1 * sy;
            const double y = -u * sy + y1 * cy;
            const double alt = std::asin(std::max(-1.0, std::min(1.0, z))) * 180.0 / PI;
            double az = std::atan2(x, y) * 180.0 / PI;
            if (az < 0.0)
                az += 360.0;

            const double row_f = std::max(0.0, std::min(90.0, alt)) / kGridStepDeg;
            int row0 = static_cast<int>(std::floor(row_f));
            row0 = std::max(0, std::min(kGridRows - 1, row0));
            const int row1 = std::min(kGridRows - 1, row0 + 1);
            const double fy = std::max(0.0, std::min(1.0, row_f - row0));
            const double col_f = az / kGridStepDeg;
            const int col0 = static_cast<int>(std::floor(col_f)) % kGridCols;
            const int col1 = (col0 + 1) % kGridCols;
            const double fx = col_f - std::floor(col_f);

            const double light = std::max(0.0, u * 0.18 + w * 0.50 + v * 0.78);
            const double shade = 0.62 + 0.38 * std::min(1.0, light);

            SurfacePixel pixel;
            pixel.offset = static_cast<quint32>(iy * imageWidth + ix);
            pixel.i00 = row0 * kGridStride + col0;
            pixel.i01 = row0 * kGridStride + col1;
            pixel.i10 = row1 * kGridStride + col0;
            pixel.i11 = row1 * kGridStride + col1;
            pixel.fx = static_cast<float>(fx);
            pixel.fy = static_cast<float>(fy);
            pixel.shade = static_cast<float>(shade);
            pixel.hasData = this->showRawData_ || alt >= this->frame_.altMinDeg;
            this->surfacePixels_.push_back(pixel);
        }
    }
    this->rebuild3DStaticLayers(view, center, scale, yawDeg, pitchDeg);
}

void beamedge::client::HemisphereWidget::rebuild3DStaticLayers(const QRect &view,
                                                               const QPointF &center,
                                                               double scale,
                                                               double yawDeg,
                                                               double pitchDeg)
{
    const double dpr = std::max(1.0, this->devicePixelRatioF());
    const QSize pixel_size(std::max(1, static_cast<int>(std::lround(view.width() * dpr))),
                           std::max(1, static_cast<int>(std::lround(view.height() * dpr))));
    this->sceneDecorLayer_ = QPixmap(pixel_size);
    this->sceneDecorLayer_.fill(Qt::transparent);
    if (scale <= 0.0 || view.width() <= 0 || view.height() <= 0)
    {
        this->sceneDecorLayer_.setDevicePixelRatio(dpr);
        return;
    }

    const double yaw = yawDeg * PI / 180.0;
    const double pitch = pitchDeg * PI / 180.0;
    const double cy = std::cos(yaw);
    const double sy = std::sin(yaw);
    const double cp = std::cos(pitch);
    const double sp = std::sin(pitch);
    constexpr double alt_begin = 0.0;

    const auto project = [&](double alt_deg, double az_deg, double *depth,
                             double radius = 1.0)
    {
        const double alt = alt_deg * PI / 180.0;
        const double az = az_deg * PI / 180.0;
        const double x = radius * std::cos(alt) * std::sin(az);
        const double y = radius * std::cos(alt) * std::cos(az);
        const double z = std::sin(alt);
        const double x1 = x * cy - y * sy;
        const double y1 = x * sy + y * cy;
        if (depth != nullptr)
            *depth = -y1 * cp + z * sp;
        return QPointF(center.x() + x1 * scale,
                       center.y() - (y1 * sp + z * cp) * scale);
    };

    const auto projectXYZ = [&](double x, double y, double z, double *depth)
    {
        const double x1 = x * cy - y * sy;
        const double y1 = x * sy + y * cy;
        if (depth != nullptr)
            *depth = -y1 * cp + z * sp;
        return QPointF(center.x() + x1 * scale,
                       center.y() - (y1 * sp + z * cp) * scale);
    };

    QPainter painter(&this->sceneDecorLayer_);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.scale(dpr, dpr);
    painter.translate(-view.left(), -view.top());
    painter.setClipRect(view);

    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(170, 170, 170, 90), 1));
    const auto drawRing = [&](double alt_deg)
    {
        if (alt_deg < alt_begin - 0.5)
            return;
        double previous_depth = 0.0;
        QPointF previous = project(alt_deg, 0.0, &previous_depth);
        for (int az = 4; az <= 360; az += 4)
        {
            double depth = 0.0;
            const QPointF point = project(alt_deg, az, &depth);
            if (previous_depth > 0.0 && depth > 0.0)
                painter.drawLine(previous, point);
            previous = point;
            previous_depth = depth;
        }
    };
    drawRing(alt_begin);
    if (alt_begin < 30.0)
        drawRing(30.0);
    if (alt_begin < 60.0)
        drawRing(60.0);
    for (int az : {0, 90, 180, 270})
    {
        double previous_depth = 0.0;
        QPointF previous = project(alt_begin, az, &previous_depth);
        for (double alt = alt_begin + 3.0; alt <= 90.0; alt += 3.0)
        {
            double depth = 0.0;
            const QPointF point = project(alt, az, &depth);
            if (previous_depth > 0.0 && depth > 0.0)
                painter.drawLine(previous, point);
            previous = point;
            previous_depth = depth;
        }
    }
    const double data_min = std::max(0.0, std::min(90.0, this->frame_.altMinDeg));
    if (data_min > 0.5)
    {
        QPolygonF boundary;
        for (int az = 0; az <= 360; az += 4)
            boundary << project(data_min, az, nullptr);
        painter.setPen(QPen(QColor(200, 185, 130, 150), 1.0, Qt::DashLine));
        painter.drawPolyline(boundary);
    }
    QPolygonF rim;
    for (int az = 0; az <= 360; az += 4)
        rim << project(alt_begin, az, nullptr);
    painter.setPen(QPen(QColor(180, 180, 180, 210), 1.4));
    painter.drawPolyline(rim);

    /* Device reference: a flat square box centred on the origin, base on XOY. */
    {
        const double half = 0.15;
        const double height = 0.03;
        struct Point3
        {
            double x;
            double y;
            double z;
        };
        struct BoxFace
        {
            QPolygonF polygon;
            QColor color;
            double depth = 0.0;
        };
        QVector<BoxFace> faces;
        const auto addFace = [&](std::initializer_list<Point3> points, const QColor &color)
        {
            BoxFace face;
            face.color = color;
            double depth_sum = 0.0;
            for (const Point3 &point : points)
            {
                double depth = 0.0;
                face.polygon << projectXYZ(point.x, point.y, point.z, &depth);
                depth_sum += depth;
            }
            face.depth = depth_sum / std::max<size_t>(1, points.size());
            faces.push_back(face);
        };
        addFace({{-half, -half, 0.0}, {half, -half, 0.0}, {half, half, 0.0}, {-half, half, 0.0}},
                QColor(42, 42, 42));
        addFace({{-half, -half, 0.0}, {half, -half, 0.0}, {half, -half, height}, {-half, -half, height}},
                QColor(68, 68, 68));
        addFace({{half, half, 0.0}, {-half, half, 0.0}, {-half, half, height}, {half, half, height}},
                QColor(58, 58, 58));
        addFace({{half, -half, 0.0}, {half, half, 0.0}, {half, half, height}, {half, -half, height}},
                QColor(52, 52, 52));
        addFace({{-half, half, 0.0}, {-half, -half, 0.0}, {-half, -half, height}, {-half, half, height}},
                QColor(78, 78, 78));
        addFace({{-half, -half, height}, {half, -half, height}, {half, half, height}, {-half, half, height}},
                QColor(100, 100, 100));
        std::sort(faces.begin(), faces.end(), [](const BoxFace &a, const BoxFace &b)
                  { return a.depth < b.depth; });
        painter.setRenderHint(QPainter::Antialiasing, true);
        for (const BoxFace &face : faces)
        {
            painter.setPen(QPen(QColor(160, 160, 160, 170), 1.0));
            painter.setBrush(face.color);
            painter.drawPath(RoundedPolygon(face.polygon, 4.0));
        }

        const auto drawAxis = [&](double x, double y, double z, const QColor &color,
                                  const QString &label)
        {
            const QPointF origin = projectXYZ(0.0, 0.0, 0.0, nullptr);
            const QPointF tip = projectXYZ(x, y, z, nullptr);
            painter.setPen(QPen(color, 2));
            painter.setBrush(Qt::NoBrush);
            painter.drawLine(origin, tip);
            QPointF direction = tip - origin;
            const double length = std::hypot(direction.x(), direction.y());
            if (length > 1.0)
            {
                direction /= length;
                const QPointF normal(-direction.y(), direction.x());
                QPolygonF arrow;
                arrow << tip << (tip - direction * 9.0 + normal * 4.0)
                      << (tip - direction * 9.0 - normal * 4.0);
                painter.setPen(Qt::NoPen);
                painter.setBrush(color);
                painter.drawPolygon(arrow);
            }
            painter.setPen(color);
            painter.setBrush(Qt::NoBrush);
            painter.drawText(QRectF(tip.x() + 5, tip.y() - 10, 20, 18),
                             Qt::AlignLeft | Qt::AlignVCenter, label);
        };
        drawAxis(0.5, 0.0, 0.0, QColor(255, 120, 110), QStringLiteral("X"));
        drawAxis(0.0, 0.5, 0.0, QColor(120, 220, 150), QStringLiteral("Y"));
        drawAxis(0.0, 0.0, 0.5, QColor(220, 220, 220), QStringLiteral("Z"));
        const QPointF origin = projectXYZ(0.0, 0.0, 0.0, nullptr);
        painter.setPen(QPen(QColor(255, 200, 120), 2));
        painter.setBrush(QColor(255, 200, 120));
        painter.drawEllipse(origin, 3.0, 3.0);
    }

    painter.setPen(kAxis);
    const double label_alt = alt_begin;
    const QPointF north = project(label_alt, 0.0, nullptr);
    const QPointF east = project(label_alt, 90.0, nullptr);
    const QPointF south = project(label_alt, 180.0, nullptr);
    const QPointF west = project(label_alt, 270.0, nullptr);
    painter.drawText(QRectF(north.x() - 20, north.y() - 22, 40, 18), Qt::AlignCenter, QStringLiteral("N"));
    painter.drawText(QRectF(east.x() + 6, east.y() - 9, 20, 18), Qt::AlignCenter, QStringLiteral("E"));
    painter.drawText(QRectF(south.x() - 20, south.y() + 4, 40, 18), Qt::AlignCenter, QStringLiteral("S"));
    painter.drawText(QRectF(west.x() - 26, west.y() - 9, 20, 18), Qt::AlignCenter, QStringLiteral("W"));
    painter.end();
    this->sceneDecorLayer_.setDevicePixelRatio(dpr);
}

double beamedge::client::HemisphereWidget::sampleColorGrid(double altDeg, double azDeg) const
{
    if (this->colorGrid_.isEmpty())
        return 0.0;
    const double row_f = std::max(0.0, std::min(90.0, altDeg)) / kGridStepDeg;
    int row0 = static_cast<int>(std::floor(row_f));
    row0 = std::max(0, std::min(kGridRows - 1, row0));
    const int row1 = std::min(kGridRows - 1, row0 + 1);
    const double fy = std::max(0.0, std::min(1.0, row_f - row0));
    double az = std::fmod(azDeg, 360.0);
    if (az < 0.0)
        az += 360.0;
    const double col_f = az / kGridStepDeg;
    const int col0 = static_cast<int>(std::floor(col_f)) % kGridCols;
    const int col1 = (col0 + 1) % kGridCols;
    const double fx = col_f - std::floor(col_f);
    const double top = this->colorGrid_[row0 * kGridStride + col0] * (1.0 - fx) +
                       this->colorGrid_[row0 * kGridStride + col1] * fx;
    const double bottom = this->colorGrid_[row1 * kGridStride + col0] * (1.0 - fx) +
                          this->colorGrid_[row1 * kGridStride + col1] * fx;
    return top * (1.0 - fy) + bottom * fy;
}

double beamedge::client::HemisphereWidget::hoverDisplayValue() const
{
    if (!this->hoverValid_ || !this->hasFrame_)
        return 0.0;
    const double color_t = this->sampleColorGrid(this->hoverAltDeg_, this->hoverAzDeg_);
    const double scale_min = this->scaleMinValue();
    const double scale_max = this->scaleMaxValue();
    if (this->mode_ == DisplayMode::SoundPressure)
    {
        if (this->scaleLocked_)
            return scale_min + color_t * (scale_max - scale_min);
        const double min_pressure = PressureFromSpl(this->frame_.minPowerDb);
        const double max_pressure = PressureFromSpl(this->frame_.maxPowerDb);
        return min_pressure + color_t * (max_pressure - min_pressure);
    }
    if (this->scaleLocked_)
        return scale_min + color_t * (scale_max - scale_min);
    return this->frame_.minPowerDb +
           color_t * (this->frame_.maxPowerDb - this->frame_.minPowerDb);
}

double beamedge::client::HemisphereWidget::scaleMinValue() const
{
    if (this->mode_ == DisplayMode::SoundPressure)
        return PressureFromSpl(this->scaleMinDb_);
    return this->scaleMinDb_;
}

double beamedge::client::HemisphereWidget::scaleMaxValue() const
{
    if (this->mode_ == DisplayMode::SoundPressure)
        return PressureFromSpl(this->scaleMaxDb_);
    return this->scaleMaxDb_;
}

QString beamedge::client::HemisphereWidget::formatValue(double value) const
{
    if (!std::isfinite(value))
        return QStringLiteral("-");
    if (this->mode_ == DisplayMode::Spl)
        return QString::number(value, 'f', 2);
    return QString::number(value, 'g', 4);
}

QString beamedge::client::HemisphereWidget::unitLabel() const
{
    return this->mode_ == DisplayMode::SoundPressure ? QStringLiteral("Pa") : QStringLiteral("dB SPL");
}

QString beamedge::client::HemisphereWidget::hoverText() const
{
    if (!this->hoverValid_ || !this->hasFrame_)
        return QString();
    return QStringLiteral("alt=%1°  az=%2°  %3 %4")
        .arg(this->hoverAltDeg_, 0, 'f', 1)
        .arg(this->hoverAzDeg_, 0, 'f', 1)
        .arg(this->formatValue(this->hoverDisplayValue()))
        .arg(this->unitLabel());
}

void beamedge::client::HemisphereWidget::drawColorBar(QPainter &painter)
{
    const QRectF bar = this->colorBarRect();
    QLinearGradient gradient(bar.topLeft(), bar.bottomLeft());
    gradient.setColorAt(0.00, this->colorFor(1.00));
    gradient.setColorAt(0.25, this->colorFor(0.75));
    gradient.setColorAt(0.50, this->colorFor(0.50));
    gradient.setColorAt(0.75, this->colorFor(0.25));
    gradient.setColorAt(1.00, this->colorFor(0.00));
    painter.fillRect(bar, gradient);
    painter.setPen(QPen(kAxis, 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(bar);
    painter.setPen(kAxis);
    painter.drawText(QRectF(bar.right() + 4, bar.top() - 18, 80, 18),
                     Qt::AlignLeft | Qt::AlignVCenter, this->unitLabel());
    painter.drawText(QRectF(bar.right() + 4, bar.top() - 4, 80, 18),
                     Qt::AlignLeft | Qt::AlignVCenter, this->formatValue(this->scaleMaxValue()));
    painter.drawText(QRectF(bar.right() + 4, bar.bottom() - 14, 80, 18),
                     Qt::AlignLeft | Qt::AlignVCenter, this->formatValue(this->scaleMinValue()));
}

void beamedge::client::HemisphereWidget::drawInfoBox(QPainter &painter)
{
    const QString alt_min =
        QStringLiteral("%1°").arg(this->hasFrame_ ? this->frame_.altMinDeg : 0.0, 0, 'f', 1);
    const QString min_spl =
        QStringLiteral("%1 dB").arg(this->hasFrame_ ? this->frame_.minPowerDb : 0.0, 0, 'f', 2);
    const QString max_spl =
        QStringLiteral("%1 dB").arg(this->hasFrame_ ? this->frame_.maxPowerDb : 0.0, 0, 'f', 2);
    struct Field
    {
        QString label;
        QString value;
    };
    const std::array<Field, 3> fields = {{
        {QStringLiteral("alt min"), alt_min},
        {QStringLiteral("min SPL"), min_spl},
        {QStringLiteral("max SPL"), max_spl},
    }};

    QFont font = this->font();
    font.setUnderline(false);
    painter.setFont(font);
    const QFontMetricsF metrics(font);
    constexpr qreal padding_x = 12.0;
    constexpr qreal padding_y = 8.0;
    constexpr qreal row_gap = 4.0;
    constexpr qreal column_gap = 12.0;
    qreal label_width = 0.0;
    qreal value_width = 0.0;
    for (const Field &field : fields)
    {
        label_width = std::max(label_width, metrics.horizontalAdvance(field.label));
        value_width = std::max(value_width, metrics.horizontalAdvance(field.value));
    }
    const qreal row_height = metrics.height();
    const qreal content_width = label_width + column_gap + value_width;
    const qreal box_width = std::min<qreal>(content_width + 2.0 * padding_x,
                                            std::max<qreal>(120.0, this->width() - 32.0));
    const qreal box_height = 2.0 * padding_y + 3.0 * row_height + 2.0 * row_gap;
    const QRectF box(16.0, 10.0, box_width, box_height);
    QPainterPath box_path;
    box_path.addRoundedRect(box, 7.0, 7.0);
    painter.fillPath(box_path, QColor(32, 32, 32, 235));
    painter.setPen(QPen(QColor(105, 105, 105, 180), 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(box_path);

    qreal row_top = box.top() + padding_y;
    for (const Field &field : fields)
    {
        const qreal text_y =
            row_top + row_height / 2.0 + (metrics.ascent() - metrics.descent()) / 2.0;
        painter.setPen(QColor(165, 165, 165));
        painter.drawText(QPointF(box.left() + padding_x, text_y), field.label);
        painter.setPen(QColor(235, 235, 235));
        const qreal value_x = box.right() - padding_x - metrics.horizontalAdvance(field.value);
        painter.drawText(QPointF(value_x, text_y), field.value);
        row_top += row_height + row_gap;
    }
}

void beamedge::client::HemisphereWidget::paint3D(QPainter &painter)
{
    const QRectF bar = this->colorBarRect();
    const QRect view(20, 58,
                     std::max(160, static_cast<int>(bar.left()) - 40),
                     std::max(160, this->height() - 88));
    if (!this->hasFrame_)
    {
        drawEmptyState(painter, this->rect(), I18N("等待空间扫描数据..."), kAxis);
        return;
    }
    if (this->imageDirty_ || this->colorGrid_.isEmpty())
    {
        this->colorGrid_ = this->buildColorGrid();
        this->imageDirty_ = false;
    }
    if (this->colorGrid_.isEmpty() || this->mismatch_)
    {
        painter.setPen(kWarning);
        painter.drawText(view, Qt::AlignCenter, I18N("扫描网格与数据点数不一致,已停止绘制"));
        this->drawInfoBox(painter);
        return;
    }

    const double yaw = this->viewYawDeg_ * PI / 180.0;
    const double pitch = this->viewPitchDeg_ * PI / 180.0;
    const double cy = std::cos(yaw);
    const double sy = std::sin(yaw);
    const double cp = std::cos(pitch);
    const double sp = std::sin(pitch);
    const double plate_radius = 1.12;
    const double top_extent = std::max(cp, plate_radius * sp);
    const double bottom_extent = plate_radius * sp;
    const double vertical_extent = std::max(0.4, top_extent + bottom_extent);
    double scale = std::min((view.width() - 24) * 0.5,
                            (view.height() - 24) / vertical_extent);
    scale *= 0.96 * this->viewZoom_;
    QPointF center(view.center().x(),
                   view.center().y() + (top_extent - bottom_extent) * 0.5 * scale);
    center += this->viewPan_;

    const auto project = [&](double alt_deg, double az_deg, double *depth,
                             double radius = 1.0)
    {
        const double alt = alt_deg * PI / 180.0;
        const double az = az_deg * PI / 180.0;
        const double x = radius * std::cos(alt) * std::sin(az);
        const double y = radius * std::cos(alt) * std::cos(az);
        const double z = std::sin(alt);
        const double x1 = x * cy - y * sy;
        const double y1 = x * sy + y * cy;
        if (depth != nullptr)
            *depth = -y1 * cp + z * sp;
        return QPointF(center.x() + x1 * scale,
                       center.y() - (y1 * sp + z * cp) * scale);
    };

    const double dpr = std::max(1.0, this->devicePixelRatioF());
    const int max_side = std::max(1, std::max(view.width(), view.height()));
    double render_scale = std::min(dpr, 480.0 / static_cast<double>(max_side));
    if (render_scale < 0.25)
        render_scale = 0.25;
    const int surface_width = std::max(1, static_cast<int>(
        std::lround(static_cast<double>(view.width()) * render_scale)));
    const int surface_height = std::max(1, static_cast<int>(
        std::lround(static_cast<double>(view.height()) * render_scale)));
    const bool plan_valid =
        this->surfacePlanValid_ &&
        this->surfacePlanWidth_ == surface_width &&
        this->surfacePlanHeight_ == surface_height &&
        this->surfacePlanView_ == view &&
        this->surfacePlanYawDeg_ == this->viewYawDeg_ &&
        this->surfacePlanPitchDeg_ == this->viewPitchDeg_ &&
        this->surfacePlanZoom_ == this->viewZoom_ &&
        this->surfacePlanPan_ == this->viewPan_ &&
        this->surfacePlanCenter_ == center &&
        this->surfacePlanScale_ == scale &&
        std::abs(this->surfacePlanAltMinDeg_ - this->frame_.altMinDeg) <= 1e-9;
    if (!plan_valid)
        this->buildSurfacePlan(view, center, scale, this->viewYawDeg_, this->viewPitchDeg_,
                               surface_width, surface_height);

    if (this->surfaceImage_.size() != QSize(surface_width, surface_height))
    {
        this->surfaceImage_ = QImage(surface_width, surface_height,
                                     QImage::Format_ARGB32_Premultiplied);
        this->surfaceImage_.fill(Qt::transparent);
    }
    QRgb *surface_pixels = reinterpret_cast<QRgb *>(this->surfaceImage_.bits());
    const QRgb *lut = ViridisLut().data();
    const double *color_grid = this->colorGrid_.constData();
    const QRgb empty_color = qRgba(45, 58, 72, 255);
    for (const SurfacePixel &pixel : this->surfacePixels_)
    {
        QRgb base = empty_color;
        if (pixel.hasData)
        {
            const double fx = static_cast<double>(pixel.fx);
            const double fy = static_cast<double>(pixel.fy);
            const double top = color_grid[pixel.i00] * (1.0 - fx) + color_grid[pixel.i01] * fx;
            const double bottom = color_grid[pixel.i10] * (1.0 - fx) + color_grid[pixel.i11] * fx;
            const double color_t = std::max(0.0, std::min(1.0, top * (1.0 - fy) + bottom * fy));
            const int index = std::min(kViridisLutSize - 1,
                                       std::max(0, static_cast<int>(color_t * (kViridisLutSize - 1) + 0.5)));
            base = lut[index];
        }
        const double shade = static_cast<double>(pixel.shade);
        const int red = std::min(255, static_cast<int>(qRed(base) * shade));
        const int green = std::min(255, static_cast<int>(qGreen(base) * shade));
        const int blue = std::min(255, static_cast<int>(qBlue(base) * shade));
        surface_pixels[pixel.offset] = qRgba(red, green, blue, 255);
    }

    painter.save();
    painter.setClipRect(view);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.drawImage(view, this->surfaceImage_);
    painter.setRenderHint(QPainter::Antialiasing, true);
    if (!this->sceneDecorLayer_.isNull())
        painter.drawPixmap(view.topLeft(), this->sceneDecorLayer_);

    const auto drawMarker = [&](double alt_deg, double az_deg, const QColor &color, bool cross)
    {
        double depth = 0.0;
        const QPointF point = project(alt_deg, az_deg, &depth);
        if (depth < -0.05)
            return;
        const auto draw_shape = [&](const QColor &pen_color, qreal width)
        {
            painter.setPen(QPen(pen_color, width));
            if (cross)
            {
                painter.drawLine(point + QPointF(-7, -7), point + QPointF(7, 7));
                painter.drawLine(point + QPointF(-7, 7), point + QPointF(7, -7));
            }
            else
            {
                painter.drawEllipse(point, 6, 6);
                painter.drawLine(point + QPointF(-9, 0), point + QPointF(9, 0));
                painter.drawLine(point + QPointF(0, -9), point + QPointF(0, 9));
            }
        };
        draw_shape(QColor(20, 20, 20, 150), 4);
        draw_shape(color, 2);
    };
    if (this->hasBeam_)
        drawMarker(this->beamAltDeg_, this->beamAzDeg_, kBeam, false);
    if (this->hasPeak_)
        drawMarker(this->peakAltDeg_, this->peakAzDeg_, kMax, true);
    painter.restore();

    this->drawColorBar(painter);
    this->drawInfoBox(painter);
}

void beamedge::client::HemisphereWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    if (this->threeD_ || !this->hasFrame_)
    {
        this->ensureBackgroundLayer(false);
        painter.drawPixmap(0, 0, this->backgroundLayer_);
        if (this->threeD_)
            this->paint3D(painter);
        else
            drawEmptyState(painter, this->rect(), I18N("等待空间扫描数据..."), kAxis);
        return;
    }

    const QRect circle = this->circleRect();
    this->ensureBackgroundLayer(true);
    painter.drawPixmap(0, 0, this->backgroundLayer_);
    this->ensureStaticLayers();

    if (this->imageDirty_ || this->image_.isNull())
        this->rebuildImage();
    if (!this->image_.isNull())
    {
        painter.drawImage(circle, this->image_);
    }

    painter.drawPixmap(circle.topLeft(), this->overlayLayer_);
    this->drawRawData(painter, circle);

    if (this->mismatch_)
    {
        painter.setPen(kWarning);
        painter.drawText(QRect(circle.left(), circle.bottom() + 10, circle.width(), 22), Qt::AlignCenter,
                         I18N("扫描网格与数据点数不一致,已停止绘制"));
    }

    if (this->hasBeam_)
    {
        QPointF beam;
        if (this->pointToWidget(GridPoint{this->beamAltDeg_, this->beamAzDeg_}, &beam))
        {
            const auto draw_shape = [&](const QColor &pen_color, qreal width)
            {
                painter.setPen(QPen(pen_color, width));
                painter.drawLine(QPointF(beam.x() - 8, beam.y()), QPointF(beam.x() + 8, beam.y()));
                painter.drawLine(QPointF(beam.x(), beam.y() - 8), QPointF(beam.x(), beam.y() + 8));
                painter.drawEllipse(beam, 6, 6);
            };
            draw_shape(QColor(20, 20, 20, 150), 4);
            draw_shape(kBeam, 2);
        }
    }

    if (this->hasPeak_)
    {
        QPointF max_point;
        if (this->pointToWidget(GridPoint{this->peakAltDeg_, this->peakAzDeg_}, &max_point))
        {
            painter.setPen(QPen(kMax, 1.5));
            painter.drawLine(QPointF(max_point.x() - 7, max_point.y() - 7), QPointF(max_point.x() + 7, max_point.y() + 7));
            painter.drawLine(QPointF(max_point.x() - 7, max_point.y() + 7), QPointF(max_point.x() + 7, max_point.y() - 7));
        }
    }

    if (this->hoverValid_)
    {
        QPointF hover;
        if (this->pointToWidget(GridPoint{this->hoverAltDeg_, this->hoverAzDeg_}, &hover))
        {
            painter.setPen(QPen(Qt::white, 1));
            painter.drawEllipse(hover, 4, 4);
        }
    }

    this->drawColorBar(painter);
    this->drawInfoBox(painter);
    this->drawOverlay(painter);
}

void beamedge::client::HemisphereWidget::drawOverlay(QPainter &painter) const
{
    if (!this->hasFrame_ || !this->cursorInside_)
        return;
    const QString text = this->hoverText();
    if (text.isEmpty())
        return;
    const QFontMetrics metrics(this->font());
    const QRect rect(24, this->height() - 34, metrics.horizontalAdvance(text) + 18, 24);
    QPainterPath label_path;
    label_path.addRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
    painter.fillPath(label_path, QColor(0, 0, 0, 160));
    painter.setPen(QPen(QColor(220, 220, 220), 1));
    painter.drawPath(label_path);
    painter.drawText(rect.adjusted(9, 0, -9, 0), Qt::AlignVCenter | Qt::AlignLeft, text);
}

void beamedge::client::HemisphereWidget::mousePressEvent(QMouseEvent *event)
{
    if (!this->threeD_)
    {
        QWidget::mousePressEvent(event);
        return;
    }
    this->lastMousePos_ = event->position().toPoint();
    const bool pan = event->button() != Qt::LeftButton ||
                     (event->modifiers() & Qt::ShiftModifier);
    this->rotating_ = event->button() == Qt::LeftButton && !pan;
    this->panning_ = pan;
    if (this->rotating_ || this->panning_)
    {
        this->setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void beamedge::client::HemisphereWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (this->threeD_ && (this->rotating_ || this->panning_))
    {
        this->rotating_ = false;
        this->panning_ = false;
        this->setCursor(Qt::OpenHandCursor);
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void beamedge::client::HemisphereWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (this->threeD_)
    {
        const QPoint position = event->position().toPoint();
        if (this->rotating_)
        {
            this->viewYawDeg_ += (position.x() - this->lastMousePos_.x()) * 0.4;
            this->viewPitchDeg_ = std::max(3.0, std::min(87.0,
                this->viewPitchDeg_ + (position.y() - this->lastMousePos_.y()) * 0.3));
            this->lastMousePos_ = position;
            this->update();
            event->accept();
            return;
        }
        if (this->panning_)
        {
            this->viewPan_ += QPointF(position - this->lastMousePos_);
            this->lastMousePos_ = position;
            this->update();
            event->accept();
            return;
        }
        return;
    }
    this->cursorPos_ = event->position().toPoint();
    this->cursorInside_ = this->circleRect().contains(this->cursorPos_);
    this->hoverValid_ = false;
    if (this->cursorInside_ && this->hasFrame_ && !this->mismatch_ && !this->colorGrid_.isEmpty())
    {
        const QRect circle = this->circleRect();
        const double radius = circle.width() / 2.0;
        const double dx = (this->cursorPos_.x() - circle.center().x()) / radius;
        const double dy = (this->cursorPos_.y() - circle.center().y()) / radius;
        const double r = std::hypot(dx, dy);
        const double alt = 90.0 * (1.0 - std::min(1.0, r));
        if (r <= 1.0 && (this->showRawData_ || alt >= this->frame_.altMinDeg))
        {
            this->hoverAltDeg_ = alt;
            this->hoverAzDeg_ = std::atan2(dx, -dy) * 180.0 / PI;
            this->hoverValid_ = true;
        }
    }
    this->update();
    QWidget::mouseMoveEvent(event);
}

void beamedge::client::HemisphereWidget::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (this->threeD_)
    {
        this->viewYawDeg_ = -20.0;
        this->viewPitchDeg_ = 40.0;
        this->viewZoom_ = 1.0;
        this->viewPan_ = QPointF();
        this->update();
        event->accept();
        return;
    }
    if (event->button() != Qt::LeftButton || !this->hasFrame_)
    {
        QWidget::mouseDoubleClickEvent(event);
        return;
    }
    const QRect circle = this->circleRect();
    if (!circle.contains(event->position().toPoint()))
        return;
    const double radius = circle.width() / 2.0;
    const double dx = (event->position().x() - circle.center().x()) / radius;
    const double dy = (event->position().y() - circle.center().y()) / radius;
    const double r = std::min(1.0, std::hypot(dx, dy));
    const double alt = 90.0 * (1.0 - r);
    const double az = std::atan2(dx, -dy) * 180.0 / PI;
    emit this->beamDirectionPicked(alt, az);
    event->accept();
}

void beamedge::client::HemisphereWidget::wheelEvent(QWheelEvent *event)
{
    if (this->threeD_)
    {
        const double factor = std::pow(1.0015, event->angleDelta().y());
        this->viewZoom_ = std::max(0.5, std::min(2.5, this->viewZoom_ * factor));
        this->update();
        event->accept();
        return;
    }
    QWidget::wheelEvent(event);
}

void beamedge::client::HemisphereWidget::leaveEvent(QEvent *event)
{
    if (this->threeD_)
    {
        QWidget::leaveEvent(event);
        return;
    }
    this->cursorInside_ = false;
    this->hoverValid_ = false;
    this->update();
    QWidget::leaveEvent(event);
}

void beamedge::client::HemisphereWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    this->update();
}
