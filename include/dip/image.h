#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace dip {

/// 通道模式：灰度单通道 / RGB 三通道
enum class ChannelMode {
    Gray = 1,
    RGB = 3
};

/// 8 位无符号整型的像素缓冲区，行优先排布
class Image {
public:
    Image() = default;
    Image(int width, int height, ChannelMode mode);

    int width() const { return width_; }
    int height() const { return height_; }
    int channels() const { return channels_; }
    ChannelMode mode() const;
    bool empty() const { return width_ <= 0 || height_ <= 0; }

    /// 像素总字节数 = 宽 * 高 * 通道数
    std::size_t size() const { return pixels_.size(); }

    std::uint8_t* data() { return pixels_.data(); }
    const std::uint8_t* data() const { return pixels_.data(); }

    std::vector<std::uint8_t>& buffer() { return pixels_; }
    const std::vector<std::uint8_t>& buffer() const { return pixels_; }

    /// 单通道访问，c 取值 [0, channels)
    std::uint8_t& at(int x, int y, int c = 0);
    const std::uint8_t& at(int x, int y, int c = 0) const;

    void fill(std::uint8_t value);

    /// 转为灰度图，RGB 按 ITU-R BT.601 权重加权
    Image toGray() const;

    /// 灰度直方图，长度 256；彩色图先转灰度
    std::vector<std::uint32_t> histogram() const;

private:
    int width_ = 0;
    int height_ = 0;
    int channels_ = 1;
    std::vector<std::uint8_t> pixels_;

    std::size_t index(int x, int y, int c) const;
};

/// 浮点结果裁剪到 [0, 255]，四舍五入
std::uint8_t clampToByte(double value);

/// 线性插值，t 取值 [0, 1]
std::uint8_t lerpByte(std::uint8_t a, std::uint8_t b, double t);

}  // namespace dip
