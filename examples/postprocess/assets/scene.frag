#version 330 core
in vec3 vColor;
in vec2 vUV;

uniform sampler2D uChecker;

out vec4 FragColor;

void main() {
    // 修改这里并保存，示例会在约 1 秒内自动重载
    vec3 tex = texture(uChecker, vUV * 2.0).rgb;
    FragColor = vec4(mix(tex, vColor, 0.35), 1.0);
}
