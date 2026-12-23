#version 450

struct Sprite {
  vec2 position;
  vec2 size;
  float angle;
  uint rectangle;
  uint color;
  float padding;
};

layout(std430, set = 0, binding = 0) readonly buffer Sprites {
  Sprite sprites[];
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
  Sprite sprite = sprites[gl_InstanceIndex];

  vec2 corner = corners[gl_VertexIndex];
  vec2 local = corner * sprite.size;
  float sine = sin(sprite.angle);
  float cosine = cos(sprite.angle);
  vec2 world = sprite.position + vec2(cosine * local.x - sine * local.y, sine * local.x + cosine * local.y);
  vec2 logical = (world - view.center) * view.zoom + view.logicalSize * 0.5;
  vec4 rectangle = rectangles[sprite.rectangle];

  gl_Position = vec4(logical.x / view.logicalSize.x * 2.0 - 1.0, 1.0 - logical.y / view.logicalSize.y * 2.0, 0.0, 1.0);
  uv = (rectangle.xy + (corner + 0.5) * rectangle.zw) / view.atlasSize;
  tint = unpackUnorm4x8(sprite.color);
}
