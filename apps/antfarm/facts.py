"""What Ant farm tells a child: facts about ants (shown in turn in the sky); the jobs and their colours; the foods; the ants' names."""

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
    "A brand-new ant is pale, almost white. It gets darker over its first few days.",
    "The first ant to find food is called a scout. It runs home and tells the others.",
    "Guard ants have big heads. They block the door and chase away bugs that come too close.",
    "Ants work as a team: lots of ants together can carry food far too big for one.",
    "In the real world, ants don't wear colours! Here, the colours show you each ant's job.",
]

ROLES = {
    "guard": ("Guard", "Keeping watch at the entrance and greeting returning foragers."),
    "digger": ("Digger", "Digging new tunnels and rooms, and carrying the sand up to the hill, one grain at a time."),
    "forager": ("Forager", "Looking for food. When it finds some, it carries it home to the pantry."),
    "nurse": ("Nurse", "Looking after the eggs, larvae and pupae, and feeding the queen."),
    "queen": ("Queen", "The mother of every ant here. All she does is lay eggs, and the nurses feed her."),
}

# what each job looks like (with colour-coded ants on): the colour of its body, and its name in the key
ROLE_COLORS = {"digger": (245, 140, 30), "forager": (70, 200, 70), "nurse": (240, 100, 205), "guard": (230, 50, 50)}
KEY = [("digger", "Diggers"), ("forager", "Foragers"), ("nurse", "Nurses"), ("guard", "Guard")]


FOODS = [("seed", "a seed", (196, 160, 92)), ("apple", "a bit of apple", (220, 70, 60)),
         ("sugar", "a sugar crystal", (250, 250, 244)), ("crumb", "a breadcrumb", (214, 170, 110))]
STRAWBERRY = ("strawberry", "a strawberry", (230, 40, 60))

NAMES = ["Pip", "Dot", "Mo", "Tilly", "Ziggy", "Pebble", "Nell", "Rosie", "Bo", "Juniper", "Max", "Lulu", "Fizz",
         "Poppy", "Ollie", "Mabel", "Rex", "Hazel", "Sunny", "Kit", "Ivy", "Bean", "Clover", "Ruby", "Moss", "Tess", "Gus",
         "Daisy", "Finn", "Mia", "Toffee", "Pearl", "Ned", "Willow", "Sprout", "Lola", "Biscuit", "Ash", "Frankie", "Wren",
         "Coco", "Teddy", "Fern", "Nibbles", "Penny", "Scout", "Honey", "Marble", "Button", "Tink", "Olive", "Jet", "Nutmeg",
         "Remy", "Sage", "Pickle", "Pudding", "Zara", "Bramble", "Peanut", "Dash"]
QUEEN = "Queen Bea"
