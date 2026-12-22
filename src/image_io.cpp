#include "dip/image_io.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace dip {
namespace {

std::string lowerExtension(const std::string& path) {
    const std::size_t dot = path.find_last_of('.');
    if (dot == std::string::npos) {
        return std::string();
    }
    std::string ext = path.substr(dot + 1);
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

void putLittleEndian(std::ofstream& out, std::uint32_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) {
        out.put(static_cast<char>((value >> (8 * i)) & 0xFF));
    }
}

std::uint32_t readLittleEndian(const std::vector<std::uint8_t>& data, std::size_t offset, int bytes) {
    std::uint32_t value = 0;
    for (int i = 0; i < bytes; ++i) {
        value |= static_cast<std::uint32_t>(data[offset + static_cast<std::size_t>(i)]) << (8 * i);
    }
    return value;
}

Image loadBmp(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("无法打开图像文件：" + path);
    }
    std::vector<std::uint8_t> raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (raw.size() < 54 || raw[0] != 'B' || raw[1] != 'M') {
        throw std::runtime_error("不是合法的 BMP 文件");
    }
    const std::uint32_t pixelOffset = readLittleEndian(raw, 10, 4);
    const std::uint32_t headerSize = readLittleEndian(raw, 14, 4);
    const int width = static_cast<int>(readLittleEndian(raw, 18, 4));
    const int height = static_cast<int>(readLittleEndian(raw, 22, 4));
    const int bitCount = static_cast<int>(readLittleEndian(raw, 28, 2));
    const std::uint32_t compression = readLittleEndian(raw, 30, 4);
    if (headerSize < 40 || compression != 0 || (bitCount != 24 && bitCount != 32)) {
        throw std::runtime_error("仅支持未压缩的 24/32 位 BMP");
    }
    const int bytesPerPixel = bitCount / 8;
    const int rowStride = ((width * bytesPerPixel + 3) / 4) * 4;
    const bool bottomUp = height > 0;
    const int absHeight = height > 0 ? height : -height;

    Image image(width, absHeight, ChannelMode::RGB);
    for (int row = 0; row < absHeight; ++row) {
        const int srcRow = bottomUp ? (absHeight - 1 - row) : row;
        const std::size_t base = pixelOffset + static_cast<std::size_t>(srcRow) * static_cast<std::size_t>(rowStride);
        if (base + static_cast<std::size_t>(rowStride) > raw.size()) {
            throw std::runtime_error("BMP 数据长度不足");
        }
        for (int x = 0; x < width; ++x) {
            const std::size_t p = base + static_cast<std::size_t>(x) * static_cast<std::size_t>(bytesPerPixel);
            image.at(x, row, 0) = raw[p + 2];
            image.at(x, row, 1) = raw[p + 1];
            image.at(x, row, 2) = raw[p + 0];
        }
    }
    return image;
}

bool saveBmp(const Image& src, const std::string& path) {
    const int width = src.width();
    const int height = src.height();
    const int rowStride = ((width * 3 + 3) / 4) * 4;
    const std::uint32_t pixelBytes = static_cast<std::uint32_t>(rowStride) * static_cast<std::uint32_t>(height);

    std::ofstream out(path, std::ios::binary);
    if (!out) {
        return false;
    }
    out.put('B');
    out.put('M');
    putLittleEndian(out, 54 + pixelBytes, 4);
    putLittleEndian(out, 0, 4);
    putLittleEndian(out, 54, 4);
    putLittleEndian(out, 40, 4);
    putLittleEndian(out, static_cast<std::uint32_t>(width), 4);
    putLittleEndian(out, static_cast<std::uint32_t>(height), 4);
    putLittleEndian(out, 1, 2);
    putLittleEndian(out, 24, 2);
    putLittleEndian(out, 0, 4);
    putLittleEndian(out, pixelBytes, 4);
    putLittleEndian(out, 2835, 4);
    putLittleEndian(out, 2835, 4);
    putLittleEndian(out, 0, 4);
    putLittleEndian(out, 0, 4);

    const std::vector<std::uint8_t> padding(static_cast<std::size_t>(rowStride - width * 3), 0);
    for (int row = height - 1; row >= 0; --row) {
        for (int x = 0; x < width; ++x) {
            if (src.channels() == 3) {
                out.put(static_cast<char>(src.at(x, row, 2)));
                out.put(static_cast<char>(src.at(x, row, 1)));
                out.put(static_cast<char>(src.at(x, row, 0)));
            } else {
                const char v = static_cast<char>(src.at(x, row));
                out.put(v);
                out.put(v);
                out.put(v);
            }
        }
        out.write(reinterpret_cast<const char*>(padding.data()), static_cast<std::streamsize>(padding.size()));
    }
    return static_cast<bool>(out);
}

/// 读取 PNM：P2/P3 为 ASCII，P5/P6 为二进制
Image loadPnm(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("无法打开图像文件：" + path);
    }
    std::string magic;
    in >> magic;
    if (magic != "P2" && magic != "P3" && magic != "P5" && magic != "P6") {
        throw std::runtime_error("仅支持 P2/P3/P5/P6 格式的 PNM 文件");
    }
    int width = 0;
    int height = 0;
    int maxValue = 0;
    in >> width >> height >> maxValue;
    if (width <= 0 || height <= 0 || maxValue <= 0) {
        throw std::runtime_error("PNM 头信息非法");
    }
    in.get();  // 跳过头部后的单个空白字符

    const bool ascii = (magic == "P2" || magic == "P3");
    const bool colored = (magic == "P3" || magic == "P6");
    Image image(width, height, colored ? ChannelMode::RGB : ChannelMode::Gray);
    const int channels = image.channels();
    const double scale = 255.0 / static_cast<double>(maxValue);

    if (ascii) {
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                for (int c = 0; c < channels; ++c) {
                    int value = 0;
                    in >> value;
                    image.at(x, y, c) = clampToByte(value * scale);
                }
            }
        }
    } else {
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                for (int c = 0; c < channels; ++c) {
                    const int value = in.get();
                    if (value == EOF) {
                        throw std::runtime_error("PNM 数据长度不足");
                    }
                    image.at(x, y, c) = clampToByte(value * scale);
                }
            }
        }
    }
    return image;
}

bool savePnm(const Image& image, const std::string& path) {
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        return false;
    }
    const bool colored = image.channels() == 3;
    out << (colored ? "P6" : "P5") << "\n" << image.width() << " " << image.height() << "\n255\n";
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            for (int c = 0; c < image.channels(); ++c) {
                out.put(static_cast<char>(image.at(x, y, c)));
            }
        }
    }
    return static_cast<bool>(out);
}

}  // namespace

bool ImageIO::isSupported(const std::string& path) {
    const std::string ext = lowerExtension(path);
    return ext == "bmp" || ext == "pgm" || ext == "ppm" || ext == "pnm";
}

Image ImageIO::load(const std::string& path) {
    const std::string ext = lowerExtension(path);
    if (ext == "bmp") {
        return loadBmp(path);
    }
    if (ext == "pgm" || ext == "ppm" || ext == "pnm") {
        return loadPnm(path);
    }
    throw std::runtime_error("不支持的图像扩展名：" + ext);
}

bool ImageIO::save(const Image& image, const std::string& path) {
    const std::string ext = lowerExtension(path);
    if (ext == "bmp") {
        return saveBmp(image, path);
    }
    if (ext == "pgm" || ext == "ppm" || ext == "pnm") {
        return savePnm(image, path);
    }
    return false;
}

}  // namespace dip
