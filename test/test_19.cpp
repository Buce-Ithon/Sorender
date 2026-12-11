// Box2D（vendor 中的源码）的冒烟测试：动态方块落到静态地面上并静止，确认库可以正常链接与模拟
#include <cmath>
#include <iostream>

#include "box2d/box2d.h"

int main() {
    b2WorldDef worldDef = b2DefaultWorldDef();
    worldDef.gravity = b2Vec2{0.0f, -10.0f};
    const b2WorldId world = b2CreateWorld(&worldDef);

    // 静态地面：中心在 y = 0，半高 0.5，顶部为 y = 0.5
    b2BodyDef groundDef = b2DefaultBodyDef();
    groundDef.position = b2Vec2{0.0f, 0.0f};
    const b2BodyId ground = b2CreateBody(world, &groundDef);
    const b2Polygon groundBox = b2MakeBox(10.0f, 0.5f);
    b2ShapeDef shapeDef = b2DefaultShapeDef();
    b2CreatePolygonShape(ground, &shapeDef, &groundBox);

    // 动态方块：从 y = 5 落下，半边长 0.5，静止时中心应为 y = 1.0
    b2BodyDef boxDef = b2DefaultBodyDef();
    boxDef.type = b2_dynamicBody;
    boxDef.position = b2Vec2{0.0f, 5.0f};
    const b2BodyId box = b2CreateBody(world, &boxDef);
    const b2Polygon boxShape = b2MakeBox(0.5f, 0.5f);
    b2CreatePolygonShape(box, &shapeDef, &boxShape);

    for (int i = 0; i < 180; ++i) {
        b2World_Step(world, 1.0f / 60.0f, 4);
    }
    const b2Vec2 position = b2Body_GetPosition(box);
    b2DestroyWorld(world);

    if (std::abs(position.y - 1.0f) < 0.01f) {
        std::cout << "Box2D 测试全部通过（方块静止在 y = " << position.y << "）\n";
        return 0;
    }
    std::cerr << "FAILED: 方块应静止在 y = 1.0，实际为 " << position.y << '\n';
    return 1;
}
