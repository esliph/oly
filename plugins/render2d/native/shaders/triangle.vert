#version 450

layout(location = 0) in vec2 position;
layout(location = 1) in vec2 texel;
layout(location = 2) in vec4 vertexColor;

layout(std140, set = 1, binding = 0) uniform View {
  vec2 center;
  vec2 logicalSize;
  vec2 atlasSize;
  vec2 origin;
  float zoom;
  float tileSize;
  uint rectangleCount;
} view;

layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 tint;

void main() {
  vec2 logical = (position - view.center) * view.zoom + view.logicalSize * 0.5;

  gl_Position = vec4(logical.x / view.logicalSize.x * 2.0 - 1.0, 1.0 - logical.y / view.logicalSize.y * 2.0, 0.0, 1.0);
  uv = texel / view.atlasSize;
  tint = vertexColor;
}
