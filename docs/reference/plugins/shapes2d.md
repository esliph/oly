# shapes2d

[Reference](../../README.md#reference) · [Plugins](README.md)

Shapes in 2D: a circle, a box and a capsule, the world forms that posing them gives (a circle, an `Aabb`, an `Obb` and a capsule), and one component per shape kind that an entity carries. The geometry functions are C++ and work on plain values, with no `World`.

## Turn it on

`PLUGINS shapes2d` in `oly_add_game` ([CMake](../cmake.md)). It depends on [essentials2d](essentials2d.md): turning it on also turns `essentials2d` on, installed before it.

```cmake
oly_add_game(<target>
  ENVIRONMENT native
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/<game>.oly
  SOURCES ${gameSources}
  DEPENDS ecs app input native_host
  PLUGINS shapes2d)
```

| | |
|---|---|
| CMake target | `oly::shapes2d`, an `INTERFACE` library |
| C++ namespace and headers | `oly::shapes2d`, `oly/shapes2d/geometry.hpp`, `oly/shapes2d/schema.generated.hpp` |
| install | none: the plugin has no `plugin.hpp`, so `setUpGame` installs nothing |
| qualified names | `shapes2d::<Name>` |
| TypeScript module | `shapes2d.generated.ts` |
| environments | `native` and `web` |

## Shapes

A local shape is measured in the space of its entity, before `WorldTransform`.

```
struct Circle { radius: f32 }
struct Box { halfWidth: f32, halfHeight: f32 }
struct Capsule { halfLength: f32, radius: f32 }
```

A world shape is the result of posing a local shape with a `WorldTransform`.

```
struct WorldCircle { centerX: f32, centerY: f32, radius: f32 }
struct Aabb { minX: f32, minY: f32, maxX: f32, maxY: f32 }
struct Obb { centerX: f32, centerY: f32, halfWidth: f32, halfHeight: f32, cosine: f32, sine: f32 }
struct WorldCapsule { startX: f32, startY: f32, endX: f32, endY: f32, radius: f32 }
```

A ray and the result of a raycast are values too.

```
struct Ray { originX: f32, originY: f32, directionX: f32, directionY: f32 }
struct RayHit { distance: f32, normalX: f32, normalY: f32 }
```

`Ray` is an origin and a unit direction. `RayHit` is how far along the ray the hit is and the outward unit normal of the shape there.

How deep two world shapes overlap is a value too.

```
struct Penetration { depth: f32, normalX: f32, normalY: f32 }
```

`Penetration` is the depth and the unit normal that separate two world shapes in the shortest way.

- An `Obb` keeps the cosine and the sine of its world angle, not the angle.
- A capsule's segment lies on the local X axis, from `-halfLength` to `+halfLength`. `WorldCapsule` keeps its two ends.

## Components

```
component CircleShape { circle: Circle }
component BoxShape { box: Box }
component CapsuleShape { capsule: Capsule }
```

An entity carries at most one shape component: the plugin does not check it. A shape has no offset and is centered on its entity; a shape away from the origin of an entity goes on a child entity with `Parent`.

## Functions

The functions are in `oly/shapes2d/geometry.hpp`, in `oly::shapes2d`, and are `inline`. They take plain values and need no `World`.

### Posing

```cpp
WorldCircle pose(const Circle& circle, const essentials2d::WorldTransform& transform);
Obb pose(const Box& box, const essentials2d::WorldTransform& transform);
WorldCapsule pose(const Capsule& capsule, const essentials2d::WorldTransform& transform);
Aabb poseAxisAligned(const Box& box, const essentials2d::WorldTransform& transform);
```

`pose` places a local shape in the world. `poseAxisAligned` ignores `transform.angle`.

| Shape | Scale |
|---|---|
| `Box` | `halfWidth · abs(scaleX)`, `halfHeight · abs(scaleY)` |
| `Circle` | `radius · max(abs(scaleX), abs(scaleY))` |
| `Capsule` | `halfLength · abs(scaleX)`, `radius · abs(scaleY)` |

- A negative scale mirrors the shape, and a mirrored shape is the same set of points: only the absolute value counts.
- A zero size is valid: a point, a segment or a circle. A negative size triggers `OLY_ASSERT` in `pose` and `poseAxisAligned`.
- The rotation turns local `(lx, ly)` to the world point `center + lx · (cosine, sine) + ly · (-sine, cosine)`. The capsule's segment lies on local X.

### Bounds

```cpp
constexpr Aabb bounds(const WorldCircle& circle);
constexpr Aabb bounds(const Aabb& box);
Aabb bounds(const Obb& box);
constexpr Aabb bounds(const WorldCapsule& capsule);
```

The smallest `Aabb` that holds the world shape, for any angle of an `Obb`.

### Point containment

```cpp
constexpr bool contains(const WorldCircle& circle, float x, float y);
constexpr bool contains(const Aabb& box, float x, float y);
bool contains(const Obb& box, float x, float y);
bool contains(const WorldCapsule& capsule, float x, float y);
```

A shape is a closed set: a point on its border is contained.

### Overlap

```cpp
constexpr bool overlaps(const WorldCircle& first, const WorldCircle& second);
bool overlaps(const WorldCircle& circle, const Aabb& box);
bool overlaps(const WorldCircle& circle, const Obb& box);
bool overlaps(const WorldCircle& circle, const WorldCapsule& capsule);
bool overlaps(const WorldCapsule& first, const WorldCapsule& second);
constexpr bool overlaps(const Aabb& first, const Aabb& second);
bool overlaps(const Aabb& first, const Obb& second);
bool overlaps(const Obb& first, const Obb& second);
bool overlaps(const WorldCapsule& capsule, const Aabb& box);
bool overlaps(const WorldCapsule& capsule, const Obb& box);
```

The 10 pairs of `WorldCircle`, `Aabb`, `Obb` and `WorldCapsule` are covered, and each takes its arguments in either order. Two shapes whose borders touch overlap. Every test is exact: distances between points and segments, and the separating axis test for two boxes, with no iteration and no tolerance.

### Raycast

```cpp
std::optional<RayHit> raycast(const Ray& ray, float maxDistance, const WorldCircle& circle);
std::optional<RayHit> raycast(const Ray& ray, float maxDistance, const Aabb& box);
std::optional<RayHit> raycast(const Ray& ray, float maxDistance, const Obb& box);
std::optional<RayHit> raycast(const Ray& ray, float maxDistance, const WorldCapsule& capsule);
```

The first point where the ray meets the shape's border within `maxDistance`, or no value.

- `ray.direction` must have length 1 (the squared length within `1e-4` of 1, which any vector normalized in `float` meets), and `maxDistance` must be finite and `>= 0`. Otherwise `OLY_ASSERT` triggers.
- The hit point is `origin + direction × distance`, and `normal` is the outward unit normal of the shape at that point. A corner of a box picks the box's x axis.
- A ray whose origin is inside the shape or on its border does not hit, so a shooter does not hit its own collider. Use `contains` to ask "inside?".
- A tangent ray hits, and a hit at exactly `maxDistance` counts.
- Every test is exact, with no iteration: a quadratic for a circle, slabs for a box (an `Obb` in its local space) and, for a capsule, the nearer of its two end circles and the sides of its box.

### Penetration

```cpp
std::optional<Penetration> penetration(const WorldCircle& first, const WorldCircle& second);
std::optional<Penetration> penetration(const WorldCircle& circle, const Obb& box);
std::optional<Penetration> penetration(const WorldCircle& circle, const WorldCapsule& capsule);
std::optional<Penetration> penetration(const Obb& first, const Obb& second);
std::optional<Penetration> penetration(const Obb& box, const WorldCapsule& capsule);
std::optional<Penetration> penetration(const WorldCapsule& first, const WorldCapsule& second);
```

How deep two shapes overlap and the way out. The normal has length 1 and points from the first argument to the second: moving the second by `normal × depth` is the shortest translation that leaves the two touching.

- It has a value exactly when `overlaps` is true for the pair, up to rounding at zero depth. `depth` is `>= 0`, and shapes that only touch give depth 0.
- A shape fully inside the other, and capsule segments that cross, give the shortest way out, not a failure.
- When several directions are equally short, the function picks a fixed one. Each shape is a core (a point, a segment or a box) grown by a radius. When the cores are apart, the normal is the direction of the closest points. When they touch or cross, the normal is the axis of least overlap: the axes of the first shape come before the ones of the second, a box gives its local x and then its local y, a segment gives only its perpendicular, and the first axis wins a tie. The normal takes the positive side of the axis when the centres are on it. With no axis at all (two circles with the same centre, for example) the normal is `(1, 0)`.
- There is no `Aabb` overload: a box collider is always an `Obb`. The six pairs above are the ones `physics2d` uses.
- The header is `oly/shapes2d/penetration.hpp`.

## In TypeScript

The game imports `shapes2d.generated.js` and gets the types and the components. `Ray`, `RayHit` and `Penetration` are generated types too. The geometry functions, `raycast` included, are C++ only.
