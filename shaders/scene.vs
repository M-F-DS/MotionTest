#version 450
layout(location=0) in vec4 aPosition;
layout(location=1) in vec4 aColor;
layout(location=0) out vec4 vColor;
/**
 * @brief Copy each triangle corner to the GPU and forward its color.
 * The application already calculated the clip-space position, so this shader only passes data along.
 */
void main() {
    gl_Position = aPosition;
    vColor = aColor;
}
