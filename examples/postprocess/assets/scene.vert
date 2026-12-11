#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aColor;
layout(location = 2) in vec2 aUV;

// 相机数据来自 UBO，与 C++ 端的 Camera 结构体布局一致
layout(std140) uniform Camera {
    mat4 view;
    mat4 projection;
    vec3 position;
};

uniform mat4 uModel;

out vec3 vColor;
out vec2 vUV;

void main() {
    vColor = aColor;
    vUV = aUV;
    gl_Position = projection * view * uModel * vec4(aPosition, 1.0);
}
