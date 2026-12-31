class_name NewsText
extends RefCounted
## Puts what happened in the campaign into words.

## Events the story tells in a window of their own.
const STORY: Array[String] = ["act_began", "key_battle_near", "key_battle_won", "key_battle_lost",
		"peace_offered", "peace_signed"]
## How a system changed hands, as the simulation names it.
const WAYS: Dictionary = {
	revolt = "%s rose up and joined %s", treaty = "%s joined %s by treaty",
	conquest = "%s was taken by force, and now belongs to %s",
	purchase = "%s was sold to %s", referendum = "%s voted to join %s",
	surrender = "%s gave up the fight and went over to %s",
}
const OFFERS: Dictionary = {
	ransom = "ransom", prisoners = "price for the prisoners", ship = "price for the ship",
	alliance = "alliance", treaty = "treaty", purchase = "purchase", referendum = "referendum",
	supplies = "supplies",
}


## A party in the middle of a sentence.
static func party_name(campaign: CampaignView, party: int) -> String:
	if party == 0:
		return "you"
	var name: String = campaign.parties[party].name
	return "the " + name.trim_prefix("The ") if name.begins_with("The ") else name


## Who holds a system, for the end of a sentence.
static func holder(campaign: CampaignView, party: int) -> String:
	match campaign.parties[party].kind:
		"independent":
			return "independent"
		"pirates":
			return "a pirate haven"
	return "held by " + party_name(campaign, party)


## What an independent world asks for.
static func favor_text(campaign: CampaignView, favor: Dictionary) -> String:
	return "send %d Materiel in supplies" % roundi(favor.materiel) if favor.band < 0 \
			else "beat " + party_name(campaign, favor.band)


static func capitalized(text: String) -> String:
	return text.left(1).to_upper() + text.substr(1)


## One event as a sentence without its date.
static func sentence(campaign: CampaignView, event: Dictionary) -> String:
	var at: String = campaign.systems[event.at].name
	var who := party_name(campaign, event.who)
	var other := party_name(campaign, event.other)
	var own: bool = event.who == 0
	var detail: String = event.detail
	match event.kind:
		"fleet_arrived":
			return "A fleet of yours has reached %s" % at
		"fleet_lost":
			return ("You have lost a whole fleet at %s" % at) if own \
					else "%s lost a whole fleet at %s" % [who, at]
		"order_failed":
			return "An order could not be carried out at %s: %s" % [at, detail]
		"order_lost":
			return "Your order for %s never arrived. Somebody must have caught the courier" % at
		"courier_caught":
			return "You caught a courier from %s at %s, with an order%s" % [other, at,
					"" if detail == "" else " to send a fleet to %s" % detail]
		"ship_repaired":
			return "%s has left the dock at %s" % [detail, at]
		"ship_built":
			return "%s is finished and waits at %s" % [detail, at]
		"militia_raised":
			return "%s has fitted out a ship for you, %s" % [at, detail]
		"crews_unpaid":
			return "There is no Materiel left to pay your crews, and their morale is falling"
		"system_changed":
			if event.other == 0 and detail == "":
				return "You handed %s over to %s" % [at, who]
			return WAYS.get(detail, "%s now belongs to %s") % [at, who]
		"battle":
			return "You won a battle against %s at %s" % [other, at] if own \
					else "%s won a battle against %s at %s" % [who, other, at]
		"ship_lost":
			return "%s was destroyed at %s" % [detail, at]
		"ship_captured":
			return "You captured %s at %s" % [detail, at] if own \
					else "%s was captured by %s at %s" % [detail, who, at]
		"ship_recovered":
			return "%s was towed home from the battle at %s" % [detail, at]
		"ship_returned":
			return "%s is yours again, at %s" % [detail, at] if own \
					else "%s went back to %s" % [detail, who]
		"prisoners_taken":
			return "You took prisoners from %s at %s" % [other, at] if own \
					else "Some of your people were captured by %s at %s" % [who, at]
		"prisoners_returned":
			return "Prisoners from your ships are home again" if own \
					else "The prisoners from %s have gone home" % who
		"offer_accepted":
			return "%s agreed: %s" % [other, OFFERS.get(detail, "your offer")]
		"offer_refused":
			return "%s said no: %s" % [other, OFFERS.get(detail, "your offer")]
		"revolt_began":
			return "The people of %s have risen against %s" % [at, other]
		"revolt_crushed":
			return "%s put down the revolt at %s" % [who, at]
		"vote_lost":
			return "%s has voted against joining you" % at
		"raided":
			return "%s was robbed by %s" % [at, other]
		"allied":
			return "%s is now your ally" % who
		"favor_asked":
			var favor: Dictionary = campaign.parties[event.who].favor
			return "%s has sent an envoy%s" % [who, "" if favor.is_empty()
					else ", and asks you to %s" % favor_text(campaign, favor)]
		"favor_done":
			return "%s thanks you for your help" % who
		"band_destroyed":
			return "That was the end of %s, at %s" % [other, at]
		"act_began", "key_battle_near":
			return event.title
		"hopeless":
			return "Your captains no longer see a way to win"
		"key_battle_won":
			return "%s: won. %s" % [event.title, event.text.trim_suffix(".")]
		"key_battle_lost":
			return "%s: lost. %s" % [event.title, event.text.trim_suffix(".")]
		"peace_offered":
			return "%s would like to talk about peace" % other
		"peace_signed":
			return "The peace is signed"
	return "Something happened at %s" % at


## A line for the log, with the day the news arrived and how old it was by then.
static func line(campaign: CampaignView, event: Dictionary) -> String:
	var age: int = event.heard - event.day
	return "Day %d: %s%s." % [event.heard, capitalized(sentence(campaign, event)),
			", %s ago" % days(age) if age > 0 else ""]


static func days(count: int) -> String:
	return "%d day%s" % [count, "" if count == 1 else "s"]


static func ship_class(id: String) -> String:
	return id.replace("_", " ")
