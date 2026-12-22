#pragma once

#include <string>

#include "dip/image.h"

namespace dip {

/// 图像增强参数集，对应平台"参数配置"模块
struct EnhanceParams {
    double brightness = 0.0;     ///< 亮度增益，范围 [-100, 100]
    double contrast = 1.0;       ///< 对比度系数，范围 [0.1, 4.0]
    double gamma = 1.0;          ///< 伽马值，范围 [0.1, 5.0]
    bool equalize = false;       ///< 是否做直方图均衡
    int medianSize = 0;          ///< 中值滤波窗口，0/3/5
    int blurRadius = 0;          ///< 高斯模糊半径，0 表示不做
    double sharpenAmount = 0.0;  ///< 锐化强度，范围 [0, 3]

    /// 参数合法性校验，返回空串表示合法，否则返回错误原因
    std::string validate() const;
    /// 参数摘要，写入历史记录与日志
    std::string toString() const;
};

/// 亮度与对比度调整：out = (in - 128) * contrast + 128 + brightness
Image adjustBrightnessContrast(const Image& src, double brightness, double contrast);

/// 伽马校正：out = 255 * (in / 255) ^ (1 / gamma)
Image gammaCorrect(const Image& src, double gamma);

/// 直方图均衡，仅对灰度通道生效，彩色图逐通道均衡
Image histogramEqualize(const Image& src);

/// 可分离高斯模糊
Image gaussianBlur(const Image& src, int radius);

/// 中值滤波去噪，窗口取 3 或 5
Image medianFilter(const Image& src, int windowSize);

/// USM 锐化：src + amount * (src - blur(src))
Image sharpen(const Image& src, double amount);

/// Otsu 自适应阈值二值化
Image otsuThreshold(const Image& src);

/// Sobel 边缘检测，输出灰度幅值图
Image sobelEdge(const Image& src);

/// 伪彩色映射，把灰度值映射为热力图配色，便于人工判读
Image pseudoColor(const Image& src);

/// 按参数流水线执行增强：伽马 -> 亮度对比度 -> 均衡 -> 中值 -> 高斯 -> 锐化
Image enhance(const Image& src, const EnhanceParams& params);

}  // namespace dip
