#pragma once

#include <array>
#include <string_view>

#include "oly/app/machine.hpp"

// Hand-written machines for the suites: what oly-schema generates for a machine, without the schema.
namespace machines {

  struct Game {};
  struct Waves {};
  struct Boss {};
  struct Many {};

}

namespace oly::app {

  template <>
  struct MachineDefinition<machines::Game> {
    static constexpr std::string_view qualifiedName = "machines::game";
    static constexpr std::array<std::string_view, 3> states = {"machines::menu", "machines::playing", "machines::gameOver"};
  };

  template <>
  struct MachineDefinition<machines::Waves> {
    static constexpr std::string_view qualifiedName = "machines::waves";
    static constexpr std::array<std::string_view, 2> states = {"machines::intermission", "machines::assault"};
  };

  template <>
  struct MachineDefinition<machines::Boss> {
    static constexpr std::string_view qualifiedName = "machines::boss";
    static constexpr std::array<std::string_view, 2> states = {"machines::idle", "machines::enraged"};
  };

  template <>
  struct MachineDefinition<machines::Many> {
    static constexpr std::string_view qualifiedName = "machines::many";
    static constexpr std::array<std::string_view, 32> states = {
      "machines::s0",
      "machines::s1",
      "machines::s2",
      "machines::s3",
      "machines::s4",
      "machines::s5",
      "machines::s6",
      "machines::s7",
      "machines::s8",
      "machines::s9",
      "machines::s10",
      "machines::s11",
      "machines::s12",
      "machines::s13",
      "machines::s14",
      "machines::s15",
      "machines::s16",
      "machines::s17",
      "machines::s18",
      "machines::s19",
      "machines::s20",
      "machines::s21",
      "machines::s22",
      "machines::s23",
      "machines::s24",
      "machines::s25",
      "machines::s26",
      "machines::s27",
      "machines::s28",
      "machines::s29",
      "machines::s30",
      "machines::s31",
    };
  };

}

namespace machines {

  inline const oly::app::Machine game = oly::app::machineOf<Game>();
  inline const oly::app::State menu{game.id, 0};
  inline const oly::app::State playing{game.id, 1};
  inline const oly::app::State gameOver{game.id, 2};

  inline const oly::app::Machine waves = oly::app::machineOf<Waves>();
  inline const oly::app::State intermission{waves.id, 0};
  inline const oly::app::State assault{waves.id, 1};

  inline const oly::app::Machine boss = oly::app::machineOf<Boss>();
  inline const oly::app::State idle{boss.id, 0};
  inline const oly::app::State enraged{boss.id, 1};

  inline const oly::app::Machine many = oly::app::machineOf<Many>();

  inline oly::app::State manyState(uint32_t index) {
    return oly::app::State{many.id, index};
  }

}
