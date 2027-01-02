#include "sim/fleet/command.hpp"

namespace sim {

const char* describe(CommandResult result) {
  switch (result) {
    case CommandResult::kAccepted:
      return "Accepted";
    case CommandResult::kUnknownShip:
      return "No such ship";
    case CommandResult::kShipNotInAction:
      return "Ship is out of action";
    case CommandResult::kCannotManeuver:
      return "It cannot maneuver";
    case CommandResult::kEnginesFailed:
      return "Its engines have failed";
    case CommandResult::kDefendersComplete:
      return "Its defenders are at full strength";
    case CommandResult::kNoCrewToSpare:
      return "It has no crew to spare";
    case CommandResult::kNoMutiny:
      return "There is no mutiny aboard";
    case CommandResult::kHasSurrendered:
      return "It has surrendered. Refuse quarter first to fire on it";
    case CommandResult::kInvalidValue:
      return "Invalid order";
    case CommandResult::kInvalidTarget:
      return "Not a valid target";
    case CommandResult::kNoBoardingCraft:
      return "No boarding craft left";
    case CommandResult::kTooManyParties:
      return "Too many parties already aboard";
    case CommandResult::kOutOfBoardingRange:
      return "Too far away to board";
    case CommandResult::kTooFastToBoard:
      return "Match speed to board";
    case CommandResult::kTargetDefended:
      return "Wear down its power first";
    case CommandResult::kNoFighters:
      return "No fighters to send";
    case CommandResult::kFightersRearming:
      return "Fighters are rearming";
    case CommandResult::kNotDecided:
      return "The battle is not decided yet";
    case CommandResult::kMustWithdraw:
      return "Your ships have to withdraw across the boundary";
    case CommandResult::kPartyAboard:
      return "A boarding party is still aboard an enemy ship";
  }
  return "";
}

}  // namespace sim
