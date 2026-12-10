#include "core/Image.h"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <string>

#include "stb_image.h"

namespace Sorender::io {

Image loadImage(const std::filesystem::path &path, int requestedChannels,
                bool flipVertically) {
    const std::string name = path.string();

    int width = 0;
    int height = 0;
    int channels = 0;
    unsigned char *data =
        stbi_load(name.c_str(), &width, &height, &channels, requestedChannels);
    if (data == nullptr) {
        throw std::runtime_error("Unable to load image " + name + ": " +
                                 stbi_failure_reason());
    }

    Image image;
    image.width = width;
    image.height = height;
    image.channels = requestedChannels != 0 ? requestedChannels : channels;
    const std::size_t size = static_cast<std::size_t>(width) *
                             static_cast<std::size_t>(height) *
                             static_cast<std::size_t>(image.channels);
    image.pixels.assign(data, data + size);
    stbi_image_free(data);

    if (flipVertically) {
        const auto rowBytes = static_cast<std::ptrdiff_t>(width) * image.channels;
        for (int y = 0; y < height / 2; ++y) {
            const auto top = image.pixels.begin() + y * rowBytes;
            const auto bottom = image.pixels.begin() + (height - 1 - y) * rowBytes;
            std::swap_ranges(top, top + rowBytes, bottom);
        }
    }
    return image;
}

}  // namespace Sorender::io
