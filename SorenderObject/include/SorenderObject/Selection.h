#ifndef SORENDER_OBJECT_SELECTION_H
#define SORENDER_OBJECT_SELECTION_H

#include <algorithm>
#include <optional>
#include <vector>

#include "SorenderObject/Object.h"

namespace SorenderObject {

// 选择状态：一个当前选中的对象（用于编辑），以及一组标记的对象（用于合并等多选操作）
class Selection {
public:
    void select(ObjectId id) noexcept { primary_ = id; }
    void deselect() noexcept { primary_.reset(); }
    [[nodiscard]] std::optional<ObjectId> primary() const noexcept { return primary_; }

    void mark(ObjectId id, bool marked) {
        const auto found = std::find(marked_.begin(), marked_.end(), id);
        if (marked && found == marked_.end()) {
            marked_.push_back(id);
        } else if (!marked && found != marked_.end()) {
            marked_.erase(found);
        }
    }
    [[nodiscard]] bool isMarked(ObjectId id) const {
        return std::find(marked_.begin(), marked_.end(), id) != marked_.end();
    }
    [[nodiscard]] const std::vector<ObjectId> &marked() const noexcept { return marked_; }
    void clearMarks() noexcept { marked_.clear(); }

    // 对象被删除时调用，去掉它的选中与标记
    void forget(ObjectId id) {
        if (primary_ == id) primary_.reset();
        mark(id, false);
    }

    void clear() noexcept {
        primary_.reset();
        marked_.clear();
    }

private:
    std::optional<ObjectId> primary_;
    std::vector<ObjectId> marked_;
};

}  // namespace SorenderObject

#endif  // SORENDER_OBJECT_SELECTION_H
