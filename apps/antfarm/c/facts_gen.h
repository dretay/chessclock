/* Made by make_facts.py from ../facts.py: don't edit. */
#pragma once

static const char *const FACTS[] = {
    "Ants can lift 10 to 50 times their own weight. That's like you carrying a car!",
    "Ants don't have ears. They feel sounds as shakes in the ground, through their feet.",
    "Ants talk with smells. They leave scent trails for the others to follow to food.",
    "Every ant in a nest is a sister! The worker ants are all daughters of the queen.",
    "A queen ant can live for more than 20 years. Worker ants live for a year or two.",
    "Ants have been on Earth for more than 100 million years, since the dinosaurs.",
    "There are about 20 quadrillion ants on Earth: 2.5 million for every person.",
    "Ants breathe through tiny holes in their sides. They don't have lungs.",
    "An ant has two stomachs: one for itself, and one to carry food to share.",
    "Ants have five eyes: two big ones, and three tiny ones on top of their heads.",
    "Ants touch antennae to say hello, and to smell if another ant is from their nest.",
    "Some ants grow their own food: leafcutter ants farm a fungus in their nests.",
    "Ants keep their nest clean. They carry rubbish out to a special dump.",
    "Baby ants hatch from eggs as larvae: little white grubs with no legs.",
    "A larva spins a cocoon and becomes a pupa. Then it comes out as a grown-up ant.",
    "Ants build rooms underground: a royal room for the queen, nurseries and pantries.",
    "When it rains, ants close the doors of their nests with little plugs of sand.",
    "The sand on top of an anthill came from underground, one grain at a time.",
    "A brand-new ant is pale, almost white. It gets darker over its first few days.",
    "The first ant to find food is called a scout. It runs home and tells the others.",
    "Guard ants have big heads. They block the door and chase away bugs that come too close.",
    "Ants work as a team: lots of ants together can carry food far too big for one.",
    "In the real world, ants don't wear colours! Here, the colours show you each ant's job."
};
#define NFACTS 23
enum { DIGGER, FORAGER, NURSE, GUARD, QUEEN };
static const char *const ROLE_NAMES[] = { "Digger", "Forager", "Nurse", "Guard", "Queen" };
static const uint32_t ROLE_COLORS[] = { 0xf58c1eu, 0x46c846u, 0xf064cdu, 0xe63232u, 0 };
static const struct { int role; const char *label; } KEY[] = { { DIGGER, "Diggers" }, { FORAGER, "Foragers" }, { NURSE, "Nurses" }, { GUARD, "Guard" } };
#define NKEY 4
static const struct { const char *kind, *words; uint32_t rgb; } FOODS[] = {
    { "seed", "a seed", 0xc4a05cu },
    { "apple", "a bit of apple", 0xdc463cu },
    { "sugar", "a sugar crystal", 0xfafaf4u },
    { "crumb", "a breadcrumb", 0xd6aa6eu },
    { "strawberry", "a strawberry", 0xe6283cu }
};
#define NFOODS 4                       /* (the last: the strawberry, an event's) */
#define STRAWBERRY 4
static const char *const NAMES[] = {
    "Pip",
    "Dot",
    "Mo",
    "Tilly",
    "Ziggy",
    "Pebble",
    "Nell",
    "Rosie",
    "Bo",
    "Juniper",
    "Max",
    "Lulu",
    "Fizz",
    "Poppy",
    "Ollie",
    "Mabel",
    "Rex",
    "Hazel",
    "Sunny",
    "Kit",
    "Ivy",
    "Bean",
    "Clover",
    "Ruby",
    "Moss",
    "Tess",
    "Gus",
    "Daisy",
    "Finn",
    "Mia",
    "Toffee",
    "Pearl",
    "Ned",
    "Willow",
    "Sprout",
    "Lola",
    "Biscuit",
    "Ash",
    "Frankie",
    "Wren",
    "Coco",
    "Teddy",
    "Fern",
    "Nibbles",
    "Penny",
    "Scout",
    "Honey",
    "Marble",
    "Button",
    "Tink",
    "Olive",
    "Jet",
    "Nutmeg",
    "Remy",
    "Sage",
    "Pickle",
    "Pudding",
    "Zara",
    "Bramble",
    "Peanut",
    "Dash"
};
#define NNAMES 61
#define QUEEN_NAME "Queen Bea"
