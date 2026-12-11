#ifndef TEST_TEST_IMAGE_H
#define TEST_TEST_IMAGE_H

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

// 写入 24 位 BMP 文件。rgbTopDown 按从上到下、从左到右排列，每像素 3 字节 RGB。
// BMP 文件按从下到上存储行，这里按格式要求转换，因此可用于检验图像方向。
inline void writeBmp(const std::filesystem::path &path, int width, int height,
                     const std::vector<unsigned char> &rgbTopDown) {
    auto putLE = [](std::vector<unsigned char> &out, std::uint32_t value,
                    int bytes) {
        for (int i = 0; i < bytes; ++i) {
            out.push_back(static_cast<unsigned char>(value >> (8 * i)));
        }
    };

    const int stride = (width * 3 + 3) & ~3;
    const auto pixelBytes = static_cast<std::uint32_t>(stride * height);

    std::vector<unsigned char> data;
    data.push_back('B');
    data.push_back('M');
    putLE(data, 54 + pixelBytes, 4);
    putLE(data, 0, 4);
    putLE(data, 54, 4);

    putLE(data, 40, 4);
    putLE(data, static_cast<std::uint32_t>(width), 4);
    putLE(data, static_cast<std::uint32_t>(height), 4);
    putLE(data, 1, 2);
    putLE(data, 24, 2);
    putLE(data, 0, 4);
    putLE(data, pixelBytes, 4);
    putLE(data, 2835, 4);
    putLE(data, 2835, 4);
    putLE(data, 0, 4);
    putLE(data, 0, 4);

    for (int row = height - 1; row >= 0; --row) {
        for (int x = 0; x < width; ++x) {
            const std::size_t i = (static_cast<std::size_t>(row) * width + x) * 3;
            data.push_back(rgbTopDown[i + 2]);  // B
            data.push_back(rgbTopDown[i + 1]);  // G
            data.push_back(rgbTopDown[i]);      // R
        }
        for (int pad = width * 3; pad < stride; ++pad) data.push_back(0);
    }

    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary)
        .write(reinterpret_cast<const char *>(data.data()),
               static_cast<std::streamsize>(data.size()));
}

#endif  // TEST_TEST_IMAGE_H
