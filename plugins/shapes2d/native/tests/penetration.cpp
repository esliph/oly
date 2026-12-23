#include "oly/shapes2d/penetration.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <numbers>
#include <optional>
#include <random>

#include "oly/shapes2d/geometry.hpp"

namespace {

  using oly::shapes2d::Obb;
  using oly::shapes2d::Penetration;
  using oly::shapes2d::WorldCapsule;
  using oly::shapes2d::WorldCircle;

  constexpr float Diagonal = std::numbers::sqrt2_v<float> / 2;
  constexpr int RandomPairs = 5000;
  constexpr int Directions = 32;

  void checkPenetration(const std::optional<Penetration>& actual, float depth, float normalX, float normalY) {
    REQUIRE(actual.has_value());
    CHECK(actual->depth == doctest::Approx(depth).epsilon(1e-4));
    CHECK(actual->normalX == doctest::Approx(normalX).epsilon(1e-4));
    CHECK(actual->normalY == doctest::Approx(normalY).epsilon(1e-4));
  }

  void checkNone(const std::optional<Penetration>& actual) {
    CHECK_FALSE(actual.has_value());
  }

  float uniform(std::mt19937& generator, float low, float high) {
    return std::uniform_real_distribution<float>(low, high)(generator);
  }

  WorldCircle randomCircle(std::mt19937& generator) {
    return WorldCircle{uniform(generator, -3.0f, 3.0f), uniform(generator, -3.0f, 3.0f), uniform(generator, 0.1f, 2.0f)};
  }

  Obb randomObb(std::mt19937& generator) {
    const float angle = uniform(generator, 0.0f, 2.0f * std::numbers::pi_v<float>);
    return Obb{uniform(generator, -3.0f, 3.0f), uniform(generator, -3.0f, 3.0f), uniform(generator, 0.1f, 2.0f),
               uniform(generator, 0.1f, 2.0f), std::cos(angle), std::sin(angle)};
  }

  WorldCapsule randomCapsule(std::mt19937& generator) {
    const float angle = uniform(generator, 0.0f, 2.0f * std::numbers::pi_v<float>);
    const float centerX = uniform(generator, -3.0f, 3.0f);
    const float centerY = uniform(generator, -3.0f, 3.0f);
    const float offsetX = uniform(generator, 0.1f, 2.0f) * std::cos(angle);
    const float offsetY = uniform(generator, 0.1f, 2.0f) * std::sin(angle);

    return WorldCapsule{centerX - offsetX, centerY - offsetY, centerX + offsetX, centerY + offsetY, uniform(generator, 0.1f, 2.0f)};
  }

  WorldCircle randomShape(std::mt19937& generator, const WorldCircle*) {
    return randomCircle(generator);
  }

  Obb randomShape(std::mt19937& generator, const Obb*) {
    return randomObb(generator);
  }

  WorldCapsule randomShape(std::mt19937& generator, const WorldCapsule*) {
    return randomCapsule(generator);
  }

  WorldCircle translated(const WorldCircle& shape, float x, float y) {
    return WorldCircle{shape.centerX + x, shape.centerY + y, shape.radius};
  }

  Obb translated(const Obb& shape, float x, float y) {
    return Obb{shape.centerX + x, shape.centerY + y, shape.halfWidth, shape.halfHeight, shape.cosine, shape.sine};
  }

  WorldCapsule translated(const WorldCapsule& shape, float x, float y) {
    return WorldCapsule{shape.startX + x, shape.startY + y, shape.endX + x, shape.endY + y, shape.radius};
  }

  template <typename First, typename Second>
  void checkAgreementWithOverlaps() {
    std::mt19937 generator(13);

    for (int index = 0; index < RandomPairs; ++index) {
      const First first = randomShape(generator, static_cast<const First*>(nullptr));
      const Second second = randomShape(generator, static_cast<const Second*>(nullptr));
      const std::optional<Penetration> result = oly::shapes2d::penetration(first, second);

      if (result && result->depth < 1e-4f) {
        continue;
      }

      CHECK(result.has_value() == oly::shapes2d::overlaps(first, second));

      if (result) {
        const float length = std::sqrt(result->normalX * result->normalX + result->normalY * result->normalY);

        CHECK(std::isfinite(result->depth));
        CHECK(std::isfinite(result->normalX));
        CHECK(std::isfinite(result->normalY));
        CHECK(result->depth >= 0.0f);
        CHECK(std::abs(length - 1.0f) <= 1e-4f);
      }
    }
  }

  template <typename First, typename Second>
  void checkShortestWayOut() {
    std::mt19937 generator(13);

    for (int index = 0; index < RandomPairs; ++index) {
      const First first = randomShape(generator, static_cast<const First*>(nullptr));
      const Second second = randomShape(generator, static_cast<const Second*>(nullptr));
      const std::optional<Penetration> result = oly::shapes2d::penetration(first, second);

      if (!result || result->depth <= 1e-2f) {
        continue;
      }

      const float separation = result->depth + 1e-3f;

      CHECK_FALSE(oly::shapes2d::overlaps(first, translated(second, result->normalX * separation, result->normalY * separation)));

      for (int direction = 0; direction < Directions; ++direction) {
        const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(direction) / Directions;
        const float distance = 0.99f * result->depth;

        CHECK(oly::shapes2d::overlaps(first, translated(second, std::cos(angle) * distance, std::sin(angle) * distance)));
      }
    }
  }

}

TEST_CASE("penetration of circle and circle") {
  const WorldCircle first{0.0f, 0.0f, 1.0f};

  checkPenetration(oly::shapes2d::penetration(first, WorldCircle{1.5f, 0.0f, 1.0f}), 0.5f, 1.0f, 0.0f);
  checkPenetration(oly::shapes2d::penetration(first, WorldCircle{-1.5f, 0.0f, 1.0f}), 0.5f, -1.0f, 0.0f);
  checkPenetration(oly::shapes2d::penetration(first, WorldCircle{0.0f, 1.5f, 1.0f}), 0.5f, 0.0f, 1.0f);
  checkPenetration(oly::shapes2d::penetration(first, WorldCircle{0.0f, -1.5f, 1.0f}), 0.5f, 0.0f, -1.0f);
  checkPenetration(oly::shapes2d::penetration(first, WorldCircle{2.0f, 0.0f, 1.0f}), 0.0f, 1.0f, 0.0f);
  checkNone(oly::shapes2d::penetration(first, WorldCircle{3.0f, 0.0f, 1.0f}));
  checkPenetration(oly::shapes2d::penetration(first, WorldCircle{0.0f, 0.0f, 1.0f}), 2.0f, 1.0f, 0.0f);
  checkPenetration(oly::shapes2d::penetration(WorldCircle{0.0f, 0.0f, 2.0f}, WorldCircle{0.25f, 0.0f, 0.5f}), 2.25f, 1.0f, 0.0f);
}

TEST_CASE("penetration of circle and obb") {
  const Obb box{0.0f, 0.0f, 2.0f, 1.0f, 1.0f, 0.0f};

  checkPenetration(oly::shapes2d::penetration(WorldCircle{2.5f, 0.0f, 1.0f}, box), 0.5f, -1.0f, 0.0f);
  checkPenetration(oly::shapes2d::penetration(WorldCircle{-2.5f, 0.0f, 1.0f}, box), 0.5f, 1.0f, 0.0f);
  checkPenetration(oly::shapes2d::penetration(WorldCircle{0.0f, 1.5f, 1.0f}, box), 0.5f, 0.0f, -1.0f);
  checkPenetration(oly::shapes2d::penetration(WorldCircle{0.0f, -1.5f, 1.0f}, box), 0.5f, 0.0f, 1.0f);
  checkPenetration(oly::shapes2d::penetration(WorldCircle{2.6f, 1.8f, 1.5f}, box), 0.5f, -0.6f, -0.8f);
  checkPenetration(oly::shapes2d::penetration(WorldCircle{0.0f, 0.5f, 1.0f}, box), 1.5f, 0.0f, -1.0f);
  checkPenetration(oly::shapes2d::penetration(WorldCircle{0.0f, 0.0f, 1.0f}, box), 2.0f, 0.0f, 1.0f);
  checkPenetration(oly::shapes2d::penetration(WorldCircle{3.0f, 0.0f, 1.0f}, box), 0.0f, -1.0f, 0.0f);
  checkNone(oly::shapes2d::penetration(WorldCircle{4.0f, 0.0f, 1.0f}, box));
  checkPenetration(oly::shapes2d::penetration(WorldCircle{0.0f, 2.5f, 1.0f}, Obb{0.0f, 0.0f, 2.0f, 1.0f, 0.0f, 1.0f}), 0.5f, 0.0f, -1.0f);
}

TEST_CASE("penetration of circle and capsule") {
  const WorldCapsule capsule{-2.0f, 0.0f, 2.0f, 0.0f, 1.0f};

  checkPenetration(oly::shapes2d::penetration(WorldCircle{0.0f, 1.5f, 1.0f}, capsule), 0.5f, 0.0f, -1.0f);
  checkPenetration(oly::shapes2d::penetration(WorldCircle{0.0f, -1.5f, 1.0f}, capsule), 0.5f, 0.0f, 1.0f);
  checkPenetration(oly::shapes2d::penetration(WorldCircle{3.5f, 0.0f, 1.0f}, capsule), 0.5f, -1.0f, 0.0f);
  checkPenetration(oly::shapes2d::penetration(WorldCircle{-3.5f, 0.0f, 1.0f}, capsule), 0.5f, 1.0f, 0.0f);
  checkPenetration(oly::shapes2d::penetration(WorldCircle{0.0f, 0.0f, 1.0f}, capsule), 2.0f, 0.0f, 1.0f);
  checkPenetration(oly::shapes2d::penetration(WorldCircle{0.0f, 2.0f, 1.0f}, capsule), 0.0f, 0.0f, -1.0f);
  checkNone(oly::shapes2d::penetration(WorldCircle{0.0f, 3.0f, 1.0f}, capsule));
  checkPenetration(oly::shapes2d::penetration(WorldCircle{0.0f, 0.0f, 1.0f}, WorldCapsule{0.0f, 0.0f, 0.0f, 0.0f, 1.0f}), 2.0f, 1.0f, 0.0f);
}

TEST_CASE("penetration of obb and obb") {
  const Obb first{0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f};

  checkPenetration(oly::shapes2d::penetration(first, Obb{1.5f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f}), 0.5f, 1.0f, 0.0f);
  checkPenetration(oly::shapes2d::penetration(first, Obb{-1.5f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f}), 0.5f, -1.0f, 0.0f);
  checkPenetration(oly::shapes2d::penetration(first, Obb{0.0f, 1.5f, 1.0f, 1.0f, 1.0f, 0.0f}), 0.5f, 0.0f, 1.0f);
  checkPenetration(oly::shapes2d::penetration(first, Obb{0.0f, -1.5f, 1.0f, 1.0f, 1.0f, 0.0f}), 0.5f, 0.0f, -1.0f);
  checkPenetration(oly::shapes2d::penetration(first, Obb{2.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f}), 0.0f, 1.0f, 0.0f);
  checkNone(oly::shapes2d::penetration(first, Obb{3.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f}));
  checkPenetration(oly::shapes2d::penetration(first, Obb{0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f}), 2.0f, 1.0f, 0.0f);
  checkPenetration(oly::shapes2d::penetration(first, Obb{2.0f, 0.0f, 1.0f, 1.0f, Diagonal, Diagonal}), std::numbers::sqrt2_v<float> - 1.0f, 1.0f,
                   0.0f);
  checkPenetration(oly::shapes2d::penetration(Obb{0.0f, 0.0f, 4.0f, 4.0f, 1.0f, 0.0f}, Obb{3.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f}), 2.0f, 1.0f, 0.0f);
}

TEST_CASE("penetration of obb and capsule") {
  const Obb box{0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f};

  checkPenetration(oly::shapes2d::penetration(box, WorldCapsule{-2.0f, 1.5f, 2.0f, 1.5f, 1.0f}), 0.5f, 0.0f, 1.0f);
  checkPenetration(oly::shapes2d::penetration(box, WorldCapsule{-2.0f, -1.5f, 2.0f, -1.5f, 1.0f}), 0.5f, 0.0f, -1.0f);
  checkPenetration(oly::shapes2d::penetration(box, WorldCapsule{1.5f, 0.0f, 4.0f, 0.0f, 1.0f}), 0.5f, 1.0f, 0.0f);
  checkPenetration(oly::shapes2d::penetration(box, WorldCapsule{-4.0f, 0.0f, -1.5f, 0.0f, 1.0f}), 0.5f, -1.0f, 0.0f);
  checkPenetration(oly::shapes2d::penetration(box, WorldCapsule{-3.0f, 0.0f, 3.0f, 0.0f, 0.5f}), 1.5f, 0.0f, 1.0f);
  checkPenetration(oly::shapes2d::penetration(box, WorldCapsule{-2.0f, 2.0f, 2.0f, 2.0f, 1.0f}), 0.0f, 0.0f, 1.0f);
  checkNone(oly::shapes2d::penetration(box, WorldCapsule{-2.0f, 3.0f, 2.0f, 3.0f, 1.0f}));
}

TEST_CASE("penetration of capsule and capsule") {
  const WorldCapsule first{-2.0f, 0.0f, 2.0f, 0.0f, 1.0f};

  checkPenetration(oly::shapes2d::penetration(first, WorldCapsule{0.0f, 1.5f, 0.0f, 4.0f, 1.0f}), 0.5f, 0.0f, 1.0f);
  checkPenetration(oly::shapes2d::penetration(first, WorldCapsule{0.0f, -4.0f, 0.0f, -1.5f, 1.0f}), 0.5f, 0.0f, -1.0f);
  checkPenetration(oly::shapes2d::penetration(first, WorldCapsule{3.5f, 0.0f, 6.0f, 0.0f, 1.0f}), 0.5f, 1.0f, 0.0f);
  checkPenetration(oly::shapes2d::penetration(first, WorldCapsule{-6.0f, 0.0f, -3.5f, 0.0f, 1.0f}), 0.5f, -1.0f, 0.0f);
  checkPenetration(oly::shapes2d::penetration(WorldCapsule{-2.0f, 0.0f, 2.0f, 0.0f, 0.5f}, WorldCapsule{0.0f, -1.0f, 0.0f, 3.0f, 0.5f}), 2.0f,
                   0.0f, 1.0f);
  checkPenetration(oly::shapes2d::penetration(first, WorldCapsule{1.0f, 0.0f, 5.0f, 0.0f, 1.0f}), 2.0f, 0.0f, 1.0f);
  checkPenetration(oly::shapes2d::penetration(first, WorldCapsule{-2.0f, 2.0f, 2.0f, 2.0f, 1.0f}), 0.0f, 0.0f, 1.0f);
  checkNone(oly::shapes2d::penetration(first, WorldCapsule{0.0f, 3.0f, 0.0f, 5.0f, 1.0f}));
  checkPenetration(oly::shapes2d::penetration(WorldCapsule{0.0f, 0.0f, 0.0f, 0.0f, 1.0f}, WorldCapsule{0.0f, 0.0f, 0.0f, 0.0f, 1.0f}), 2.0f,
                   1.0f, 0.0f);
}

TEST_CASE("penetration agrees with overlaps") {
  checkAgreementWithOverlaps<WorldCircle, WorldCircle>();
  checkAgreementWithOverlaps<WorldCircle, Obb>();
  checkAgreementWithOverlaps<WorldCircle, WorldCapsule>();
  checkAgreementWithOverlaps<Obb, Obb>();
  checkAgreementWithOverlaps<Obb, WorldCapsule>();
  checkAgreementWithOverlaps<WorldCapsule, WorldCapsule>();
}

TEST_CASE("penetration is the shortest way out and leaves the pair touching") {
  checkShortestWayOut<WorldCircle, WorldCircle>();
  checkShortestWayOut<WorldCircle, Obb>();
  checkShortestWayOut<WorldCircle, WorldCapsule>();
  checkShortestWayOut<Obb, Obb>();
  checkShortestWayOut<Obb, WorldCapsule>();
  checkShortestWayOut<WorldCapsule, WorldCapsule>();
}
