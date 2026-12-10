#ifndef CORE_IMAGE_H
#define CORE_IMAGE_H

#include <filesystem>
#include <vector>

namespace Sorender::io {

// 解码后的 8 位图像，像素按行从上到下排列
struct Image {
    int width = 0;
    int height = 0;
    int channels = 0;
    std::vector<unsigned char> pixels;
};

// 使用 stb_image 解码图像。requestedChannels 为 0 时保持文件原有的通道数，
// 否则转换为指定通道数（1 到 4）。flipVertically 为 true 时把第一行变为图像底部，
// 与 OpenGL 纹理坐标的原点一致。解码失败时抛出 std::runtime_error。
Image loadImage(const std::filesystem::path &path, int requestedChannels = 0,
                bool flipVertically = false);

}  // namespace Sorender::io

#endif  // CORE_IMAGE_H
