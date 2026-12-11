#include "SorenderObject/Scene.h"

#include <algorithm>
#include <charconv>
#include <limits>
#include <stdexcept>
#include <system_error>
#include <unordered_map>
#include <utility>

namespace SorenderObject {

namespace {

// 实体之间保留的间隙：碰撞停在距离障碍物 kSkin 的位置，避免浮点误差造成穿透
constexpr float kSkin = 1e-4f;

// 按空白字符切分，忽略空白与 \r
std::vector<std::string_view> splitTokens(std::string_view line) {
    std::vector<std::string_view> tokens;
    std::size_t begin = 0;
    while (begin < line.size()) {
        const std::size_t end = line.find_first_of(" \t\r", begin);
        const std::size_t stop = end == std::string_view::npos ? line.size() : end;
        if (stop > begin) tokens.push_back(line.substr(begin, stop - begin));
        begin = stop + 1;
    }
    return tokens;
}

// 严格重叠：只接触边界不算
bool strictlyOverlaps(const Bounds &a, const Bounds &b) {
    return a.min.x < b.max.x && b.min.x < a.max.x && a.min.y < b.max.y && b.min.y < a.max.y;
}

}  // namespace

ObjectId Scene::add(std::unique_ptr<Object> object) { return insert(nextId_, std::move(object)); }

ObjectId Scene::insert(ObjectId id, std::unique_ptr<Object> object) {
    if (bound_) object->bindParameters(*bound_, prefixFor(id));
    entries_.push_back({id, std::move(object)});
    nextId_ = std::max(nextId_, id + 1);
    return id;
}

bool Scene::remove(ObjectId id) {
    for (auto it = entries_.begin(); it != entries_.end(); ++it) {
        if (it->id != id) continue;
        if (bound_) bound_->removePrefix(prefixFor(id) + ".");
        selection_.forget(id);
        entries_.erase(it);
        return true;
    }
    return false;
}

void Scene::clear() {
    while (!entries_.empty()) remove(entries_.back().id);
    selection_.clear();
}

Object *Scene::find(ObjectId id) {
    const Entry *found = entry(id);
    return found ? found->object.get() : nullptr;
}

const Object *Scene::find(ObjectId id) const {
    const Entry *found = entry(id);
    return found ? found->object.get() : nullptr;
}

std::vector<ObjectId> Scene::ids() const {
    std::vector<ObjectId> result;
    result.reserve(entries_.size());
    for (const Entry &e : entries_) result.push_back(e.id);
    return result;
}

std::optional<ObjectId> Scene::hitTest(glm::vec2 point) const {
    for (auto it = entries_.rbegin(); it != entries_.rend(); ++it) {
        if (it->object->contains(point)) return it->id;
    }
    return std::nullopt;
}

std::vector<ObjectId> Scene::overlapping(const Bounds &box) const {
    std::vector<ObjectId> result;
    for (const Entry &e : entries_) {
        if (e.object->bounds().overlaps(box)) result.push_back(e.id);
    }
    return result;
}

void Scene::group(const std::vector<ObjectId> &ids) {
    std::vector<Object *> members;
    for (ObjectId id : ids) {
        if (Object *object = find(id)) members.push_back(object);
    }
    if (members.empty()) return;
    const int groupId = nextGroup_++;
    for (Object *object : members) object->group_ = groupId;
}

void Scene::ungroup(ObjectId id) {
    const Entry *found = entry(id);
    if (!found || found->object->group_ < 0) return;
    const int groupId = found->object->group_;
    for (Entry &e : entries_) {
        if (e.object->group_ == groupId) e.object->group_ = -1;
    }
}

std::vector<ObjectId> Scene::groupMembers(ObjectId id) const {
    const Entry *found = entry(id);
    if (!found) return {};
    const int groupId = found->object->group_;
    if (groupId < 0) return {id};
    std::vector<ObjectId> members;
    for (const Entry &e : entries_) {
        if (e.object->group_ == groupId) members.push_back(e.id);
    }
    return members;
}

void Scene::translateGroup(ObjectId id, glm::vec2 delta) {
    for (ObjectId member : groupMembers(id)) {
        if (Object *object = find(member)) object->translate(delta);
    }
}

// 把与其他实体重叠的对象推到穿透最浅的一侧（边界外侧 kSkin 处）。
// 重叠可能来自拖动、编辑属性等不经过碰撞检测的操作
void Scene::pushOutOfSolids(Object &mover, ObjectId id) {
    for (int iteration = 0; iteration < 4; ++iteration) {
        bool pushed = false;
        for (const Entry &e : entries_) {
            if (e.id == id || !e.object->solid) continue;
            const Bounds box = e.object->collisionBox();
            const Bounds me = mover.collisionBox();
            if (!strictlyOverlaps(me, box)) continue;

            const float right = box.max.x - me.min.x;
            const float left = me.max.x - box.min.x;
            const float up = box.max.y - me.min.y;
            const float down = me.max.y - box.min.y;
            const float best = std::min(std::min(right, left), std::min(up, down));
            if (best == right) {
                mover.translate({right + kSkin, 0.0f});
            } else if (best == left) {
                mover.translate({-(left + kSkin), 0.0f});
            } else if (best == up) {
                mover.translate({0.0f, up + kSkin});
            } else {
                mover.translate({0.0f, -(down + kSkin)});
            }
            pushed = true;
        }
        if (!pushed) break;
    }
}

// 扫掠 AABB：移动的矩形以左下角为代表点，障碍物向外扩展移动矩形的尺寸（闵可夫斯基和）。
// 代表点沿 remaining 移动，求第一次进入扩展区域的时间，停在接触点后沿接触面滑动
glm::vec2 Scene::moveWithCollision(ObjectId id, glm::vec2 delta) {
    Object *mover = find(id);
    if (!mover) return glm::vec2(0.0f);
    if (!mover->solid) {  // 非实体没有碰撞箱，直接移动
        mover->translate(delta);
        return delta;
    }

    pushOutOfSolids(*mover, id);

    glm::vec2 total(0.0f);
    glm::vec2 remaining = delta;
    for (int pass = 0; pass < 4 && glm::length(remaining) > 1e-9f; ++pass) {
        const Bounds me = mover->collisionBox();
        const glm::vec2 size = me.size();
        const glm::vec2 origin = me.min;
        const glm::vec2 moverCenter = (me.min + me.max) * 0.5f;

        float hitTime = 1.0f;
        int hitAxis = -1;
        for (const Entry &e : entries_) {
            if (e.id == id || !e.object->solid) continue;
            const Bounds box = e.object->collisionBox();
            const glm::vec2 lo = box.min - size - glm::vec2(kSkin);
            const glm::vec2 hi = box.max + glm::vec2(kSkin);

            // 已经处在扩展区域内（距离障碍物不超过 kSkin）：朝障碍物移动时在穿透最浅的轴上阻挡
            if (glm::all(glm::greaterThan(origin, lo)) && glm::all(glm::lessThan(origin, hi))) {
                const glm::vec2 boxCenter = (box.min + box.max) * 0.5f;
                int axis = 0;
                float shallowest = std::numeric_limits<float>::max();
                for (int a = 0; a < 2; ++a) {
                    const float depth = std::min(origin[a] - lo[a], hi[a] - origin[a]);
                    if (depth < shallowest) {
                        shallowest = depth;
                        axis = a;
                    }
                }
                const bool towards = moverCenter[axis] < boxCenter[axis] ? remaining[axis] > 0.0f
                                                                        : remaining[axis] < 0.0f;
                if (towards && 0.0f < hitTime) {
                    hitTime = 0.0f;
                    hitAxis = axis;
                }
                continue;
            }

            // 扫掠测试：代表点沿 remaining 移动，求进入与离开扩展区域的时间
            float enter = -std::numeric_limits<float>::max();
            float exit = std::numeric_limits<float>::max();
            int axis = -1;
            bool miss = false;
            for (int a = 0; a < 2; ++a) {
                if (remaining[a] == 0.0f) {
                    if (origin[a] <= lo[a] || origin[a] >= hi[a]) {
                        miss = true;
                        break;
                    }
                    continue;
                }
                const float t0 = (lo[a] - origin[a]) / remaining[a];
                const float t1 = (hi[a] - origin[a]) / remaining[a];
                if (std::min(t0, t1) > enter) {
                    enter = std::min(t0, t1);
                    axis = a;
                }
                exit = std::min(exit, std::max(t0, t1));
            }
            if (miss || axis < 0 || enter < 0.0f || enter > exit || enter >= hitTime) continue;
            hitTime = enter;
            hitAxis = axis;
        }

        const float t = hitAxis < 0 ? 1.0f : hitTime;
        const glm::vec2 step = remaining * t;
        mover->translate(step);
        total += step;
        if (hitAxis < 0) break;

        // 沿接触面滑动：去掉垂直于接触面的分量，继续移动剩余的距离
        remaining *= 1.0f - t;
        remaining[hitAxis] = 0.0f;
    }
    return total;
}

bool Scene::step(float dt) {
    bool anyMoved = false;
    for (Entry &e : entries_) {
        Object &object = *e.object;
        if (object.gravity != 0.0f) object.fallSpeed -= object.gravity * dt;
        if (object.fallSpeed == 0.0f) continue;

        const glm::vec2 delta(0.0f, object.fallSpeed * dt);
        glm::vec2 actual = delta;
        if (object.solid) {
            actual = moveWithCollision(e.id, delta);
        } else {
            object.translate(delta);
        }
        if (actual.y != delta.y) object.fallSpeed = 0.0f;  // 被挡住：落地或碰到顶部
        if (glm::length(actual) > 0.0f) anyMoved = true;
    }
    return anyMoved;
}

Bounds Scene::groupBounds(ObjectId id) const {
    const std::vector<ObjectId> members = groupMembers(id);
    if (members.empty()) return {};
    Bounds result = find(members.front())->bounds();
    for (std::size_t i = 1; i < members.size(); ++i) {
        result = result.united(find(members[i])->bounds());
    }
    return result;
}

void Scene::bindParameters(Sorender::params::ParameterSet &set) {
    unbindParameters();
    bound_ = &set;
    for (Entry &e : entries_) e.object->bindParameters(set, prefixFor(e.id));
}

void Scene::unbindParameters() {
    if (!bound_) return;
    for (const Entry &e : entries_) bound_->removePrefix(prefixFor(e.id) + ".");
    bound_ = nullptr;
}

std::string Scene::toText() {
    std::string text;
    for (Entry &e : entries_) {
        ObjectWriter writer;
        e.object->writeFields(writer);
        text += "object ";
        text += e.object->type();
        text += ' ';
        text += std::to_string(e.id);
        text += ' ';
        text += std::to_string(e.object->group_);
        text += writer.text();
        text += '\n';
    }
    return text;
}

void Scene::loadText(std::string_view text, const ObjectRegistry &registry) {
    clear();

    auto parseLine = [this, &registry](std::string_view line) {
        const std::vector<std::string_view> tokens = splitTokens(line);
        if (tokens.empty() || tokens[0].front() == '#') return;
        if (tokens.size() < 4 || tokens[0] != "object") {
            throw std::runtime_error("格式应为 object <类型> <ID> <组号> 字段=数值 ...");
        }

        std::unique_ptr<Object> object = registry.create(tokens[1]);
        if (!object) throw std::runtime_error("未知的对象类型: " + std::string(tokens[1]));

        ObjectId id = 0;
        auto [idEnd, idError] = std::from_chars(tokens[2].data(), tokens[2].data() + tokens[2].size(), id);
        if (idError != std::errc{} || idEnd != tokens[2].data() + tokens[2].size()) {
            throw std::runtime_error("对象 ID 无效: " + std::string(tokens[2]));
        }
        if (entry(id)) throw std::runtime_error("对象 ID 重复: " + std::to_string(id));

        int group = -1;
        auto [groupEnd, groupError] = std::from_chars(tokens[3].data(), tokens[3].data() + tokens[3].size(), group);
        if (groupError != std::errc{} || groupEnd != tokens[3].data() + tokens[3].size()) {
            throw std::runtime_error("组号无效: " + std::string(tokens[3]));
        }

        std::unordered_map<std::string, std::string> values;
        for (std::size_t i = 4; i < tokens.size(); ++i) {
            const std::size_t equal = tokens[i].find('=');
            if (equal == std::string_view::npos) {
                throw std::runtime_error("字段格式应为 名称=数值: " + std::string(tokens[i]));
            }
            values[std::string(tokens[i].substr(0, equal))] = std::string(tokens[i].substr(equal + 1));
        }
        ObjectReader reader(values);
        object->readFields(reader);

        object->group_ = group;
        insert(id, std::move(object));
        nextGroup_ = std::max(nextGroup_, group + 1);
    };

    std::size_t lineNumber = 0;
    std::size_t begin = 0;
    while (begin <= text.size()) {
        std::size_t end = text.find('\n', begin);
        if (end == std::string_view::npos) end = text.size();
        ++lineNumber;
        const std::string_view line = text.substr(begin, end - begin);
        begin = end + 1;
        try {
            parseLine(line);
        } catch (const std::runtime_error &e) {
            throw std::runtime_error("第 " + std::to_string(lineNumber) + " 行：" + e.what());
        }
    }
}

Scene::Entry *Scene::entry(ObjectId id) {
    for (Entry &e : entries_) {
        if (e.id == id) return &e;
    }
    return nullptr;
}

const Scene::Entry *Scene::entry(ObjectId id) const {
    for (const Entry &e : entries_) {
        if (e.id == id) return &e;
    }
    return nullptr;
}

std::string Scene::prefixFor(ObjectId id) { return "object." + std::to_string(id); }

}  // namespace SorenderObject
