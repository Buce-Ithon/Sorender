#version 330 core
in vec2 vUV;
uniform sampler2D uInput;
out vec4 FragColor;

void main() {
    vec3 color = texture(uInput, vUV).rgb;
    // 去色一半，再加暗角
    float luma = dot(color, vec3(0.299, 0.587, 0.114));
    vec2 d = vUV - 0.5;
    float vignette = 1.0 - dot(d, d) * 1.2;
    FragColor = vec4(mix(color, vec3(luma), 0.5) * vignette, 1.0);
}
