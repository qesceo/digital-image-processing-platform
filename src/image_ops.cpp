#include "dip/image_ops.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <sstream>
#include <vector>

namespace dip {
namespace {

/// 生成归一化高斯核，半径 r，sigma = max(1, r / 2)
std::vector<double> gaussianKernel(int radius) {
    std::vector<double> kernel(static_cast<std::size_t>(2 * radius + 1));
    const double sigma = std::max(1.0, radius / 2.0);
    const double denom = 2.0 * sigma * sigma;
    double sum = 0.0;
    for (int i = -radius; i <= radius; ++i) {
        const double v = std::exp(-(i * i) / denom);
        kernel[static_cast<std::size_t>(i + radius)] = v;
        sum += v;
    }
    for (double& v : kernel) {
        v /= sum;
    }
    return kernel;
}

/// 卷积到临时浮点缓冲，统一处理边界（镜像填充）
std::vector<double> convolveSeparable(const Image& src, const std::vector<double>& kernel, bool horizontal) {
    const int radius = static_cast<int>(kernel.size() / 2);
    std::vector<double> out(src.size(), 0.0);
    const int w = src.width();
    const int h = src.height();
    const int c = src.channels();
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            for (int ch = 0; ch < c; ++ch) {
                double acc = 0.0;
                for (int k = -radius; k <= radius; ++k) {
                    int sx = horizontal ? x + k : x;
                    int sy = horizontal ? y : y + k;
                    sx = std::clamp(sx, 0, w - 1);
                    sy = std::clamp(sy, 0, h - 1);
                    acc += kernel[static_cast<std::size_t>(k + radius)] * src.at(sx, sy, ch);
                }
                out[(static_cast<std::size_t>(y) * w + x) * c + ch] = acc;
            }
        }
    }
    return out;
}

Image fromFloatBuffer(const std::vector<double>& buffer, int w, int h, int c) {
    Image out(w, h, c == 3 ? ChannelMode::RGB : ChannelMode::Gray);
    for (std::size_t i = 0; i < buffer.size(); ++i) {
        out.buffer()[i] = clampToByte(buffer[i]);
    }
    return out;
}

}  // namespace

std::string EnhanceParams::validate() const {
    if (brightness < -100.0 || brightness > 100.0) {
        return "亮度增益应在 [-100, 100] 区间";
    }
    if (contrast < 0.1 || contrast > 4.0) {
        return "对比度系数应在 [0.1, 4.0] 区间";
    }
    if (gamma < 0.1 || gamma > 5.0) {
        return "伽马值应在 [0.1, 5.0] 区间";
    }
    if (medianSize != 0 && medianSize != 3 && medianSize != 5) {
        return "中值滤波窗口仅支持 0、3、5";
    }
    if (blurRadius < 0 || blurRadius > 10) {
        return "高斯半径应在 [0, 10] 区间";
    }
    if (sharpenAmount < 0.0 || sharpenAmount > 3.0) {
        return "锐化强度应在 [0, 3] 区间";
    }
    return std::string();
}

std::string EnhanceParams::toString() const {
    std::ostringstream oss;
    oss << "亮度=" << brightness << ",对比度=" << contrast << ",伽马=" << gamma
        << ",均衡=" << (equalize ? "开" : "关") << ",中值=" << medianSize
        << ",高斯=" << blurRadius << ",锐化=" << sharpenAmount;
    return oss.str();
}

Image adjustBrightnessContrast(const Image& src, double brightness, double contrast) {
    Image out = src;
    std::array<std::uint8_t, 256> lut{};
    for (int i = 0; i < 256; ++i) {
        const double v = (static_cast<double>(i) - 128.0) * contrast + 128.0 + brightness;
        lut[static_cast<std::size_t>(i)] = clampToByte(v);
    }
    for (std::uint8_t& px : out.buffer()) {
        px = lut[px];
    }
    return out;
}

Image gammaCorrect(const Image& src, double gamma) {
    Image out = src;
    std::array<std::uint8_t, 256> lut{};
    const double inv = 1.0 / std::max(0.01, gamma);
    for (int i = 0; i < 256; ++i) {
        const double normalized = static_cast<double>(i) / 255.0;
        lut[static_cast<std::size_t>(i)] = clampToByte(255.0 * std::pow(normalized, inv));
    }
    for (std::uint8_t& px : out.buffer()) {
        px = lut[px];
    }
    return out;
}

Image histogramEqualize(const Image& src) {
    Image out = src;
    const int w = src.width();
    const int h = src.height();
    const int c = src.channels();
    const double total = static_cast<double>(w) * static_cast<double>(h);
    for (int ch = 0; ch < c; ++ch) {
        std::array<std::uint32_t, 256> hist{};
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                ++hist[src.at(x, y, ch)];
            }
        }
        std::array<std::uint8_t, 256> lut{};
        double cumulative = 0.0;
        for (int i = 0; i < 256; ++i) {
            cumulative += hist[static_cast<std::size_t>(i)];
            lut[static_cast<std::size_t>(i)] = clampToByte(cumulative / total * 255.0);
        }
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                out.at(x, y, ch) = lut[src.at(x, y, ch)];
            }
        }
    }
    return out;
}

Image gaussianBlur(const Image& src, int radius) {
    if (radius <= 0) {
        return src;
    }
    const std::vector<double> kernel = gaussianKernel(radius);
    const std::vector<double> horizontal = convolveSeparable(src, kernel, true);
    Image stage = fromFloatBuffer(horizontal, src.width(), src.height(), src.channels());
    const std::vector<double> vertical = convolveSeparable(stage, kernel, false);
    return fromFloatBuffer(vertical, src.width(), src.height(), src.channels());
}

Image medianFilter(const Image& src, int windowSize) {
    if (windowSize < 3) {
        return src;
    }
    const int half = windowSize / 2;
    Image out(src.width(), src.height(), src.mode());
    const int w = src.width();
    const int h = src.height();
    const int c = src.channels();
    std::vector<int> window;
    window.reserve(static_cast<std::size_t>(windowSize * windowSize));
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            for (int ch = 0; ch < c; ++ch) {
                window.clear();
                for (int dy = -half; dy <= half; ++dy) {
                    for (int dx = -half; dx <= half; ++dx) {
                        const int sx = std::clamp(x + dx, 0, w - 1);
                        const int sy = std::clamp(y + dy, 0, h - 1);
                        window.push_back(src.at(sx, sy, ch));
                    }
                }
                const std::size_t mid = window.size() / 2;
                std::nth_element(window.begin(), window.begin() + static_cast<std::ptrdiff_t>(mid), window.end());
                out.at(x, y, ch) = static_cast<std::uint8_t>(window[mid]);
            }
        }
    }
    return out;
}

Image sharpen(const Image& src, double amount) {
    if (amount <= 0.0) {
        return src;
    }
    const Image blurred = gaussianBlur(src, 2);
    Image out = src;
    for (std::size_t i = 0; i < out.buffer().size(); ++i) {
        const double detail = static_cast<double>(src.buffer()[i]) - static_cast<double>(blurred.buffer()[i]);
        out.buffer()[i] = clampToByte(static_cast<double>(src.buffer()[i]) + amount * detail);
    }
    return out;
}

Image otsuThreshold(const Image& src) {
    const Image gray = src.toGray();
    const std::vector<std::uint32_t> hist = gray.histogram();
    const double total = static_cast<double>(gray.width()) * static_cast<double>(gray.height());
    double sumAll = 0.0;
    for (int i = 0; i < 256; ++i) {
        sumAll += static_cast<double>(i) * hist[static_cast<std::size_t>(i)];
    }
    double sumBackground = 0.0;
    double weightBackground = 0.0;
    double bestVariance = -1.0;
    int threshold = 128;
    for (int t = 0; t < 256; ++t) {
        weightBackground += hist[static_cast<std::size_t>(t)];
        if (weightBackground == 0.0) {
            continue;
        }
        const double weightForeground = total - weightBackground;
        if (weightForeground == 0.0) {
            break;
        }
        sumBackground += static_cast<double>(t) * hist[static_cast<std::size_t>(t)];
        const double meanBackground = sumBackground / weightBackground;
        const double meanForeground = (sumAll - sumBackground) / weightForeground;
        const double diff = meanBackground - meanForeground;
        const double variance = weightBackground * weightForeground * diff * diff;
        if (variance > bestVariance) {
            bestVariance = variance;
            threshold = t;
        }
    }
    Image out(gray.width(), gray.height(), ChannelMode::Gray);
    for (int y = 0; y < gray.height(); ++y) {
        for (int x = 0; x < gray.width(); ++x) {
            out.at(x, y) = gray.at(x, y) > threshold ? 255 : 0;
        }
    }
    return out;
}

Image sobelEdge(const Image& src) {
    const Image gray = src.toGray();
    const int w = gray.width();
    const int h = gray.height();
    Image out(w, h, ChannelMode::Gray);
    const int gx[3][3] = {{-1, 0, 1}, {-2, 0, 2}, {-1, 0, 1}};
    const int gy[3][3] = {{-1, -2, -1}, {0, 0, 0}, {1, 2, 1}};
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            double sx = 0.0;
            double sy = 0.0;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const int px = std::clamp(x + dx, 0, w - 1);
                    const int py = std::clamp(y + dy, 0, h - 1);
                    const double v = gray.at(px, py);
                    sx += v * gx[dy + 1][dx + 1];
                    sy += v * gy[dy + 1][dx + 1];
                }
            }
            out.at(x, y) = clampToByte(std::sqrt(sx * sx + sy * sy));
        }
    }
    return out;
}

Image pseudoColor(const Image& src) {
    const Image gray = src.toGray();
    Image out(gray.width(), gray.height(), ChannelMode::RGB);
    for (int y = 0; y < gray.height(); ++y) {
        for (int x = 0; x < gray.width(); ++x) {
            const double t = static_cast<double>(gray.at(x, y)) / 255.0;
            const double r = std::clamp(1.5 * t, 0.0, 1.0) * 255.0;
            const double g = std::clamp(1.0 - std::fabs(t - 0.5) * 2.0, 0.0, 1.0) * 255.0;
            const double b = std::clamp(1.0 - 1.5 * t, 0.0, 1.0) * 255.0;
            out.at(x, y, 0) = clampToByte(r);
            out.at(x, y, 1) = clampToByte(g);
            out.at(x, y, 2) = clampToByte(b);
        }
    }
    return out;
}

Image enhance(const Image& src, const EnhanceParams& params) {
    Image result = src;
    if (std::fabs(params.gamma - 1.0) > 1e-6) {
        result = gammaCorrect(result, params.gamma);
    }
    if (std::fabs(params.brightness) > 1e-6 || std::fabs(params.contrast - 1.0) > 1e-6) {
        result = adjustBrightnessContrast(result, params.brightness, params.contrast);
    }
    if (params.equalize) {
        result = histogramEqualize(result);
    }
    if (params.medianSize >= 3) {
        result = medianFilter(result, params.medianSize);
    }
    if (params.blurRadius > 0) {
        result = gaussianBlur(result, params.blurRadius);
    }
    if (params.sharpenAmount > 0.0) {
        result = sharpen(result, params.sharpenAmount);
    }
    return result;
}

}  // namespace dip
