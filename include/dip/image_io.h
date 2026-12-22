#pragma once

#include <string>

#include "dip/image.h"

namespace dip {

/// 图像读写：支持 BMP（24/32 位）与 PGM/PPM（P2/P3/P5/P6），无需第三方库
class ImageIO {
public:
    /// 按扩展名自动识别格式读取
    static Image load(const std::string& path);

    /// 按扩展名自动识别格式保存，返回是否成功
    static bool save(const Image& image, const std::string& path);

    /// 是否为平台支持的图像扩展名
    static bool isSupported(const std::string& path);
};

}  // namespace dip
