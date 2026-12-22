#include "dip/image.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace dip {

std::uint8_t clampToByte(double value) {
    if (value <= 0.0) {
        return 0;
    }
    if (value >= 255.0) {
        return 255;
    }
    return static_cast<std::uint8_t>(value + 0.5);
}

std::uint8_t lerpByte(std::uint8_t a, std::uint8_t b, double t) {
    return clampToByte(static_cast<double>(a) + (static_cast<double>(b) - static_cast<double>(a)) * t);
}

Image::Image(int width, int height, ChannelMode mode)
    : width_(width),
      height_(height),
      channels_(static_cast<int>(mode)) {
    if (width <= 0 || height <= 0) {
        throw std::invalid_argument("图像宽高必须为正数");
    }
    pixels_.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) *
                       static_cast<std::size_t>(channels_),
                   0);
}

ChannelMode Image::mode() const {
    return channels_ == 3 ? ChannelMode::RGB : ChannelMode::Gray;
}

std::size_t Image::index(int x, int y, int c) const {
    return (static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) +
            static_cast<std::size_t>(x)) *
               static_cast<std::size_t>(channels_) +
           static_cast<std::size_t>(c);
}

std::uint8_t& Image::at(int x, int y, int c) {
    return pixels_[index(x, y, c)];
}

const std::uint8_t& Image::at(int x, int y, int c) const {
    return pixels_[index(x, y, c)];
}

void Image::fill(std::uint8_t value) {
    std::fill(pixels_.begin(), pixels_.end(), value);
}

Image Image::toGray() const {
    if (channels_ == 1) {
        return *this;
    }
    Image gray(width_, height_, ChannelMode::Gray);
    for (int y = 0; y < height_; ++y) {
        for (int x = 0; x < width_; ++x) {
            const double r = at(x, y, 0);
            const double g = at(x, y, 1);
            const double b = at(x, y, 2);
            gray.at(x, y) = clampToByte(0.299 * r + 0.587 * g + 0.114 * b);
        }
    }
    return gray;
}

std::vector<std::uint32_t> Image::histogram() const {
    std::vector<std::uint32_t> hist(256, 0);
    const Image gray = toGray();
    for (int y = 0; y < gray.height(); ++y) {
        for (int x = 0; x < gray.width(); ++x) {
            ++hist[gray.at(x, y)];
        }
    }
    return hist;
}

}  // namespace dip
