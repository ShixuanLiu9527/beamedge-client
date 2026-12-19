#include "ui/widgets/hemisphere_widget.h"

#include <algorithm>
#include <cmath>
#include <array>
#include <limits>
#include <vector>
#include <QFontMetrics>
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
    constexpr int kViridisLutSize = 512;
    constexpr double kInterpSigmaFactor = 0.33;
    const QColor kBackground(16, 24, 32);
    const QColor kCircle(10, 18, 26);
    const QColor kGrid(76, 96, 116);
    const QColor kAxis(190, 205, 220);
    const QColor kWarning(255, 180, 60);
    const QColor kBeam(80, 210, 255);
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

    const int neighbors = std::min(point_count, kInterpNeighbors);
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

    /* Gaussian normalized-convolution kernel bandwidth from the actual point density. */
    const double alt_min_rad = std::max(0.0, std::min(PI / 2.0 - 1e-6,
                                                      this->frame_.altMinDeg * PI / 180.0));
    const double coverage_area = std::max(1e-6, 2.0 * PI * (1.0 - std::sin(alt_min_rad)));
    const double spacing = std::sqrt(2.0 * coverage_area /
                                     (std::sqrt(3.0) * static_cast<double>(point_count)));
    const double sigma = std::max(1e-4, kInterpSigmaFactor * spacing);
    const double kappa = 1.0 / (sigma * sigma);

    const int node_count = kGridRows * kGridCols;
    this->interpIndices_.resize(node_count * neighbors);
    this->interpWeights_.resize(node_count * neighbors);
    this->interpNeighborCount_ = neighbors;

    std::array<double, kInterpNeighbors> best_dot{};
    std::array<int, kInterpNeighbors> best_index{};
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
    if (this->interpolationDirty_ || this->interpNeighborCount_ <= 0 ||
        this->interpIndices_.size() !=
            static_cast<qsizetype>(kGridRows * kGridCols * this->interpNeighborCount_))
        this->rebuildInterpolationPlan();
    if (this->interpNeighborCount_ <= 0)
    {
        this->hasPeak_ = false;
        return QVector<double>();
    }

    const double scale_min = this->scaleMinValue();
    const double scale_max = this->scaleMaxValue();
    const double scale_span = std::max(1e-12, scale_max - scale_min);
    const double frame_min_linear = std::pow(10.0, this->frame_.minPowerDb / 10.0);
    const double frame_max_linear = std::pow(10.0, this->frame_.maxPowerDb / 10.0);
    QVector<double> color_values;
    color_values.reserve(this->grid_.size());
    for (int i = 0; i < this->frame_.values.size(); ++i)
    {
        const double db = this->frame_.powerDbAt(i);
        const double display = this->mode_ == DisplayMode::Linear
                                   ? std::pow(10.0, db / 10.0)
                                   : db;
        double color_t = 0.0;
        if (this->scaleLocked_)
            color_t = (display - scale_min) / scale_span;
        else if (this->mode_ == DisplayMode::Linear)
            color_t = frame_max_linear > frame_min_linear
                          ? (display - frame_min_linear) / (frame_max_linear - frame_min_linear)
                          : 0.0;
        else
            color_t = static_cast<double>(this->frame_.values[i]) / 65535.0;
        color_values.push_back(color_t);
    }

    /* Smooth the sparse Fibonacci samples with a Gaussian kernel normalized at each node. */
    QVector<double> color_grid(kGridRows * kGridStride, 0.0);
    const int neighbors = this->interpNeighborCount_;
    const int *indices = this->interpIndices_.constData();
    const float *weights = this->interpWeights_.constData();
    const double *values = color_values.constData();
    double max_value = std::numeric_limits<double>::lowest();
    int max_row = -1;
    int max_col = 0;
    for (int row = 0; row < kGridRows; ++row)
    {
        const bool valid_alt =
            static_cast<double>(row) * kGridStepDeg >= this->frame_.altMinDeg - 1e-9;
        const int row_base = row * kGridCols;
        for (int col = 0; col < kGridCols; ++col)
        {
            const size_t base = static_cast<size_t>((row_base + col) * neighbors);
            double value = 0.0;
            for (int j = 0; j < neighbors; ++j)
                value += static_cast<double>(weights[base + static_cast<size_t>(j)]) *
                         values[indices[base + static_cast<size_t>(j)]];
            color_grid[row * kGridStride + col] = value;
            if (valid_alt && value > max_value)
            {
                max_value = value;
                max_row = row;
                max_col = col;
            }
        }
        color_grid[row * kGridStride + kGridCols] = color_grid[row * kGridStride];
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
    const int resolution = std::max(64, std::min(1024, static_cast<int>(
        std::lround(static_cast<double>(this->resolution_) * dpr))));
    if (!this->imagePlanValid_ || this->imagePlanResolution_ != resolution ||
        std::abs(this->imagePlanAltMinDeg_ - this->frame_.altMinDeg) > 1e-9)
        this->buildImagePlan(resolution, this->frame_.altMinDeg);

    this->image_ = QImage(resolution, resolution, QImage::Format_ARGB32_Premultiplied);
    this->image_.fill(Qt::transparent);
    QRgb *pixels = reinterpret_cast<QRgb *>(this->image_.bits());
    const auto &lut = ViridisLut();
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
        pixels[pixel.offset] = lut[static_cast<size_t>(index)];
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
            pixel.hasData = alt >= this->frame_.altMinDeg;
            this->surfacePixels_.push_back(pixel);
        }
    }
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
    if (this->mode_ == DisplayMode::Linear)
    {
        if (this->scaleLocked_)
            return scale_min + color_t * (scale_max - scale_min);
        const double min_linear = std::pow(10.0, this->frame_.minPowerDb / 10.0);
        const double max_linear = std::pow(10.0, this->frame_.maxPowerDb / 10.0);
        return min_linear + color_t * (max_linear - min_linear);
    }
    if (this->scaleLocked_)
        return scale_min + color_t * (scale_max - scale_min);
    return this->frame_.minPowerDb +
           color_t * (this->frame_.maxPowerDb - this->frame_.minPowerDb);
}

double beamedge::client::HemisphereWidget::scaleMinValue() const
{
    if (this->mode_ == DisplayMode::Linear)
        return std::pow(10.0, this->scaleMinDb_ / 10.0);
    return this->scaleMinDb_;
}

double beamedge::client::HemisphereWidget::scaleMaxValue() const
{
    if (this->mode_ == DisplayMode::Linear)
        return std::pow(10.0, this->scaleMaxDb_ / 10.0);
    return this->scaleMaxDb_;
}

QString beamedge::client::HemisphereWidget::formatValue(double value) const
{
    if (!std::isfinite(value))
        return QStringLiteral("-");
    if (this->mode_ == DisplayMode::PowerDb)
        return QString::number(value, 'f', 2);
    return QString::number(value, 'g', 4);
}

QString beamedge::client::HemisphereWidget::unitLabel() const
{
    return this->mode_ == DisplayMode::Linear ? QStringLiteral("a.u.") : QStringLiteral("dB");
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
    for (int y = 0; y < static_cast<int>(bar.height()); y++)
    {
        const double t = 1.0 - static_cast<double>(y) / std::max(1.0, bar.height() - 1.0);
        painter.setPen(this->colorFor(t));
        painter.drawLine(QPointF(bar.left(), bar.top() + y), QPointF(bar.right(), bar.top() + y));
    }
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

void beamedge::client::HemisphereWidget::drawTitle(QPainter &painter)
{
    painter.setPen(kAxis);
    painter.setFont(this->font());
    const QString title = I18N("空间扫描能量   平滑插值  %1").arg(this->unitLabel());
    painter.drawText(QRect(20, 14, this->width() - 40, 20),
                     Qt::AlignLeft | Qt::AlignVCenter, title);
    const QString min_text = this->formatValue(this->scaleMinValue()) + QLatin1Char(' ') + this->unitLabel();
    const QString max_text = this->formatValue(this->scaleMaxValue()) + QLatin1Char(' ') + this->unitLabel();
    const QString subtitle = I18N("alt_min=%1°  min=%2  max=%3")
                                 .arg(this->hasFrame_ ? this->frame_.altMinDeg : 0.0, 0, 'f', 1)
                                 .arg(min_text, max_text);
    painter.drawText(QRect(20, 36, this->width() - 40, 20),
                     Qt::AlignLeft | Qt::AlignVCenter, subtitle);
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
        this->drawTitle(painter);
        return;
    }

    const double yaw = this->viewYawDeg_ * PI / 180.0;
    const double pitch = this->viewPitchDeg_ * PI / 180.0;
    const double cy = std::cos(yaw);
    const double sy = std::sin(yaw);
    const double cp = std::cos(pitch);
    const double sp = std::sin(pitch);
    const double alt_begin = 0.0;
    const double rim_radius = 1.0;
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

    const auto projectXYZ = [&](double x, double y, double z, double *depth)
    {
        const double x1 = x * cy - y * sy;
        const double y1 = x * sy + y * cy;
        if (depth != nullptr)
            *depth = -y1 * cp + z * sp;
        return QPointF(center.x() + x1 * scale,
                       center.y() - (y1 * sp + z * cp) * scale);
    };

    painter.save();
    painter.setClipRect(view);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(22, 31, 41, 210));
    for (int az = 0; az < 360; az += 4)
    {
        QPolygonF quad;
        quad << project(alt_begin, az, nullptr, rim_radius)
             << project(alt_begin, az + 4, nullptr, rim_radius)
             << project(alt_begin, az + 4, nullptr, plate_radius)
             << project(alt_begin, az, nullptr, plate_radius);
        painter.drawPolygon(quad);
    }
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(92, 122, 148, 130), 1));
    for (int az = 0; az < 360; az += 30)
        painter.drawLine(project(alt_begin, az, nullptr, rim_radius),
                         project(alt_begin, az, nullptr, plate_radius));
    QPolygonF plate;
    for (int az = 0; az <= 360; az += 4)
        plate << project(alt_begin, az, nullptr, plate_radius);
    painter.drawPolyline(plate);
    painter.restore();

    const double dpr = std::max(1.0, this->devicePixelRatioF());
    const int max_side = std::max(1, std::max(view.width(), view.height()));
    double render_scale = std::min(dpr, 800.0 / static_cast<double>(max_side));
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

    this->surfaceImage_.fill(Qt::transparent);
    QRgb *surface_pixels = reinterpret_cast<QRgb *>(this->surfaceImage_.bits());
    const auto &lut = ViridisLut();
    const double *color_grid = this->colorGrid_.constData();
    for (const SurfacePixel &pixel : this->surfacePixels_)
    {
        QRgb base = qRgba(45, 58, 72, 255);
        if (pixel.hasData)
        {
            const double fx = static_cast<double>(pixel.fx);
            const double fy = static_cast<double>(pixel.fy);
            const double top = color_grid[pixel.i00] * (1.0 - fx) + color_grid[pixel.i01] * fx;
            const double bottom = color_grid[pixel.i10] * (1.0 - fx) + color_grid[pixel.i11] * fx;
            const double color_t = std::max(0.0, std::min(1.0, top * (1.0 - fy) + bottom * fy));
            const int index = std::min(kViridisLutSize - 1,
                                       std::max(0, static_cast<int>(color_t * (kViridisLutSize - 1) + 0.5)));
            base = lut[static_cast<size_t>(index)];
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

    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(160, 185, 205, 90), 1));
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
        painter.setPen(QPen(QColor(210, 190, 120, 150), 1.0, Qt::DashLine));
        painter.drawPolyline(boundary);
    }
    QPolygonF rim;
    for (int az = 0; az <= 360; az += 4)
        rim << project(alt_begin, az, nullptr);
    painter.setPen(QPen(QColor(150, 178, 200, 210), 1.4));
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
                QColor(20, 44, 58));
        addFace({{-half, -half, 0.0}, {half, -half, 0.0}, {half, -half, height}, {-half, -half, height}},
                QColor(34, 68, 86));
        addFace({{half, half, 0.0}, {-half, half, 0.0}, {-half, half, height}, {half, half, height}},
                QColor(30, 58, 74));
        addFace({{half, -half, 0.0}, {half, half, 0.0}, {half, half, height}, {half, -half, height}},
                QColor(27, 54, 68));
        addFace({{-half, half, 0.0}, {-half, -half, 0.0}, {-half, -half, height}, {-half, half, height}},
                QColor(40, 80, 98));
        addFace({{-half, -half, height}, {half, -half, height}, {half, half, height}, {-half, half, height}},
                QColor(52, 100, 122));
        std::sort(faces.begin(), faces.end(), [](const BoxFace &a, const BoxFace &b)
                  { return a.depth < b.depth; });
        painter.setRenderHint(QPainter::Antialiasing, true);
        for (const BoxFace &face : faces)
        {
            painter.setPen(QPen(QColor(130, 160, 180, 170), 1.0));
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
        drawAxis(0.0, 0.0, 0.5, QColor(110, 165, 255), QStringLiteral("Z"));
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

    const auto drawMarker = [&](double alt_deg, double az_deg, const QColor &color, bool cross)
    {
        double depth = 0.0;
        const QPointF point = project(alt_deg, az_deg, &depth);
        if (depth < -0.05)
            return;
        painter.setPen(QPen(color, 2));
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
    if (this->hasBeam_)
        drawMarker(this->beamAltDeg_, this->beamAzDeg_, kBeam, false);
    if (this->hasPeak_)
        drawMarker(this->peakAltDeg_, this->peakAzDeg_, kMax, true);
    painter.restore();

    this->drawColorBar(painter);
    this->drawTitle(painter);
}

void beamedge::client::HemisphereWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath background_path;
    background_path.addRoundedRect(QRectF(this->rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
    painter.fillPath(background_path, kBackground);

    if (this->threeD_)
    {
        this->paint3D(painter);
        return;
    }

    const QRect circle = this->circleRect();
    if (!this->hasFrame_)
    {
        drawEmptyState(painter, this->rect(), I18N("等待空间扫描数据..."), kAxis);
        return;
    }

    painter.setPen(QPen(kAxis, 1.2));
    painter.setBrush(kCircle);
    painter.drawEllipse(circle);

    if (this->imageDirty_ || this->image_.isNull())
        this->rebuildImage();
    if (!this->image_.isNull())
    {
        painter.save();
        QPainterPath clip;
        clip.addEllipse(circle);
        painter.setClipPath(clip);
        painter.drawImage(circle, this->image_);
        painter.restore();
    }

    if (this->mismatch_)
    {
        painter.setPen(kWarning);
        painter.drawText(QRect(circle.left(), circle.bottom() + 10, circle.width(), 22), Qt::AlignCenter,
                         I18N("扫描网格与数据点数不一致,已停止绘制"));
    }

    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(kGrid, 1));
    for (int alt = 30; alt < 90; alt += 30)
    {
        const double radius = circle.width() / 2.0 * (1.0 - alt / 90.0);
        const QRectF ring(circle.center().x() - radius, circle.center().y() - radius, radius * 2.0, radius * 2.0);
        painter.drawEllipse(ring);
    }
    painter.drawLine(circle.center().x(), circle.top(), circle.center().x(), circle.bottom());
    painter.drawLine(circle.left(), circle.center().y(), circle.right(), circle.center().y());

    const double alt_min_radius = circle.width() / 2.0 * (1.0 - this->frame_.altMinDeg / 90.0);
    if (this->frame_.altMinDeg > 0.01 && alt_min_radius > 1.0)
    {
        painter.setPen(QPen(kWarning, 1, Qt::DashLine));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(QRectF(circle.center().x() - alt_min_radius,
                                   circle.center().y() - alt_min_radius,
                                   alt_min_radius * 2.0,
                                   alt_min_radius * 2.0));
    }

    painter.setPen(kAxis);
    painter.drawText(QRect(circle.center().x() - 20, circle.top() + 2, 40, 20), Qt::AlignCenter, "N");
    painter.drawText(QRect(circle.right() - 22, circle.center().y() - 10, 20, 20), Qt::AlignCenter, "E");
    painter.drawText(QRect(circle.center().x() - 20, circle.bottom() - 22, 40, 20), Qt::AlignCenter, "S");
    painter.drawText(QRect(circle.left() + 2, circle.center().y() - 10, 20, 20), Qt::AlignCenter, "W");

    if (this->hasBeam_)
    {
        QPointF beam;
        if (this->pointToWidget(GridPoint{this->beamAltDeg_, this->beamAzDeg_}, &beam))
        {
            painter.setPen(QPen(kBeam, 2));
            painter.drawLine(QPointF(beam.x() - 8, beam.y()), QPointF(beam.x() + 8, beam.y()));
            painter.drawLine(QPointF(beam.x(), beam.y() - 8), QPointF(beam.x(), beam.y() + 8));
            painter.drawEllipse(beam, 6, 6);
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

    /* XYZ reference in the 2D top view: X right, Y up, Z out of the screen. */
    {
        const QPointF origin = circle.center();
        const double axis_length = circle.width() * 0.22;
        const auto draw2DAxis = [&](const QPointF &tip, const QColor &color, const QString &label)
        {
            painter.setPen(QPen(color, 1.6));
            painter.setBrush(Qt::NoBrush);
            painter.drawLine(origin, tip);
            QPointF direction = tip - origin;
            const double length = std::hypot(direction.x(), direction.y());
            if (length > 1.0)
            {
                direction /= length;
                const QPointF normal(-direction.y(), direction.x());
                QPolygonF arrow;
                arrow << tip << (tip - direction * 7.0 + normal * 3.5)
                      << (tip - direction * 7.0 - normal * 3.5);
                painter.setPen(Qt::NoPen);
                painter.setBrush(color);
                painter.drawPolygon(arrow);
            }
            painter.setPen(color);
            painter.setBrush(Qt::NoBrush);
            painter.drawText(QRectF(tip.x() + 4, tip.y() - 9, 20, 18),
                             Qt::AlignLeft | Qt::AlignVCenter, label);
        };
        const QColor axis_x(255, 120, 110);
        const QColor axis_y(120, 220, 150);
        const QColor axis_z(110, 165, 255);
        draw2DAxis(origin + QPointF(axis_length, 0.0), axis_x, QStringLiteral("X"));
        draw2DAxis(origin + QPointF(0.0, -axis_length), axis_y, QStringLiteral("Y"));
        painter.setPen(QPen(axis_z, 1.6));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(origin, 6.0, 6.0);
        painter.setBrush(axis_z);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(origin, 2.0, 2.0);
        painter.setPen(axis_z);
        painter.drawText(QRectF(origin.x() - 22, origin.y() - 22, 18, 18),
                         Qt::AlignCenter, QStringLiteral("Z"));
    }

    this->drawColorBar(painter);
    this->drawTitle(painter);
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
    painter.setPen(QPen(QColor(120, 200, 255), 1));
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
        if (r <= 1.0 && alt >= this->frame_.altMinDeg)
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
