#version 450

layout(std430, set = 0, binding = 0) readonly buffer Tiles {
  uint tiles[];
};

layout(std430, set = 0, binding = 1) readonly buffer Rectangles {
  vec4 rectangles[];
};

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

const vec2 corners[6] = vec2[](vec2(-0.5, -0.5), vec2(0.5, -0.5), vec2(0.5, 0.5), vec2(-0.5, -0.5), vec2(0.5, 0.5), vec2(-0.5, 0.5));

void main() {
  int instance = gl_InstanceIndex;
  uint word = tiles[instance / 2];
  uint index = (instance % 2 == 0) ? (word & 0xFFFFu) : (word >> 16);

  tint = vec4(1.0);

  if (index >= view.rectangleCount) {
    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
    uv = vec2(0.0);

    return;
  }

  vec2 corner = corners[gl_VertexIndex];
  vec2 world = view.origin + (vec2(instance % 32, instance / 32) + corner + 0.5) * view.tileSize;
  vec2 logical = (world - view.center) * view.zoom + view.logicalSize * 0.5;
  vec4 rectangle = rectangles[index];

  gl_Position = vec4(logical.x / view.logicalSize.x * 2.0 - 1.0, 1.0 - logical.y / view.logicalSize.y * 2.0, 0.0, 1.0);
  uv = (rectangle.xy + (corner + 0.5) * rectangle.zw) / view.atlasSize;
}
