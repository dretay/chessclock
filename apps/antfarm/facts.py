"""What Ant farm tells a child: facts about ants (shown in turn in the sky), and what each ant is doing
(when one is tapped)."""

FACTS = [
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
]

ROLES = {
    "guard": ("Guard", "Keeping watch at the entrance and greeting returning foragers."),
    "digger": ("Digger", "Digging new tunnels and rooms, and carrying the sand up to the hill, one grain at a time."),
    "forager": ("Forager", "Looking for food. When it finds some, it carries it home to the pantry."),
    "nurse": ("Nurse", "Looking after the eggs, larvae and pupae: cleaning them and moving them about."),
    "queen": ("The queen", "The mother of every ant here. All she does is lay eggs, and the others feed her."),
}

FOODS = [("seed", "a seed", (196, 160, 92)), ("apple", "a bit of apple", (220, 70, 60)),
         ("sugar", "a sugar crystal", (250, 250, 244)), ("crumb", "a breadcrumb", (214, 170, 110))]
