"""What the tour goes round, in order out from the Sun: the card's words (what it is, four facts, a little
about it) and the close-up (its picture, its moons going round it, the Earth beside it to scale).

Moons: (picture, name, orbital period in days, across px (their orbit's half-width on the screen), backwards);
their orbits are seen nearly edge-on (k: their height / width), so they pass in front and behind. Distances
and sizes are squeezed and stretched to fit; the order, and who goes round faster, is real.
"""

TOUR = [
    {"key": "sun", "orbit": None, "kicker": "OUR STAR", "name": "The Sun", "tagline": "The star in the middle of it all",
     "facts": [("Size", "109 Earths across"), ("Surface", "5,500 °C"), ("Age", "4.6 billion years"), ("Its light", "8 minutes to reach us")],
     "story": "The Sun is a giant ball of glowing gas. Deep inside, it squeezes hydrogen into helium, and that makes the light and "
              "heat that keep us warm. A million Earths would fit inside it. The dark spots are cooler patches, each as big as Earth.",
     "art": "big_sun", "R": 168, "moons": [], "k": 0.2, "scale": ("earth_3", 444, 372),
     "caption": "Loops of glowing gas leap off its edge"},
    {"key": "mercury", "orbit": "Mercury", "kicker": "PLANET 1", "name": "Mercury", "tagline": "The smallest, closest planet",
     "facts": [("From the Sun", "58 million km"), ("A year", "88 Earth days"), ("A day", "176 Earth days"), ("Moons", "none")],
     "story": "Mercury races round the Sun faster than any other planet. With almost no air to hold the heat, its days are hot "
              "enough to melt lead and its nights are colder than Antarctica. It's covered in craters, like our Moon.",
     "art": "big_mercury", "R": 96, "moons": [], "k": 0.2, "caption": "Craters from billions of years of space rocks"},
    {"key": "venus", "orbit": "Venus", "kicker": "PLANET 2", "name": "Venus", "tagline": "The hottest planet",
     "facts": [("From the Sun", "108 million km"), ("A year", "225 Earth days"), ("A day", "117 Earth days"), ("Moons", "none")],
     "story": "Venus is wrapped in thick clouds that trap the Sun's heat, so it's even hotter than Mercury: about 465 °C, all day "
              "and all night. It spins backwards, very slowly. After the Moon, it's the brightest thing in the night sky.",
     "art": "big_venus", "R": 108, "moons": [], "k": 0.2, "caption": "Under the clouds: a rocky world hot enough to melt lead"},
    {"key": "earth", "orbit": "Earth", "kicker": "PLANET 3", "name": "Earth", "tagline": "Home",
     "facts": [("From the Sun", "150 million km"), ("A year", "365¼ days"), ("A day", "24 hours"), ("Moons", "1")],
     "story": "The only planet we know of with life. Oceans cover more than two thirds of it, and its air keeps us warm. The tiny "
              "dot whizzing round close in is the International Space Station: it goes round 16 times a day.",
     "art": "big_earth", "R": 104, "k": 0.18, "iss": True,
     "moons": [("moon", "Moon", 27.32, 202, False)], "caption": "The Moon, and the Space Station close in"},
    {"key": "mars", "orbit": "Mars", "kicker": "PLANET 4", "name": "Mars", "tagline": "The red planet",
     "facts": [("From the Sun", "228 million km"), ("A year", "687 Earth days"), ("A day", "24 h 37 min"), ("Moons", "2")],
     "story": "Mars is red because its dust is rusty. It has the tallest volcano in the solar system, Olympus Mons, nearly three "
              "times as tall as Everest, and ice caps at its poles. Robots have been driving across it for more than 20 years.",
     "art": "big_mars", "R": 100, "k": 0.2,
     "moons": [("phobos", "Phobos", 0.319, 150, False), ("deimos", "Deimos", 1.263, 205, False)],
     "caption": "Phobos and Deimos: two tiny, lumpy moons"},
    {"key": "jupiter", "orbit": "Jupiter", "kicker": "PLANET 5", "name": "Jupiter", "tagline": "The biggest planet",
     "facts": [("From the Sun", "778 million km"), ("A year", "12 Earth years"), ("A day", "10 hours"), ("Moons", "more than 90")],
     "story": "Jupiter is a giant ball of gas, so big that all the other planets would fit inside it. The Great Red Spot is a "
              "storm wider than Earth that has been blowing for hundreds of years. Galileo found its four biggest moons in 1610.",
     "art": "big_jupiter", "R": 122, "k": 0.12, "scale": ("earth_22", 50, 408),
     "moons": [("io", "Io", 1.769, 158, False), ("europa", "Europa", 3.551, 182, False), ("ganymede", "Ganymede", 7.155, 206, False),
               ("callisto", "Callisto", 16.689, 228, False)],
     "caption": "Io, Europa, Ganymede and Callisto"},
    {"key": "saturn", "orbit": "Saturn", "kicker": "PLANET 6", "name": "Saturn", "tagline": "The ringed planet",
     "facts": [("From the Sun", "1.4 billion km"), ("A year", "29 Earth years"), ("A day", "10½ hours"), ("Moons", "more than 200")],
     "story": "Saturn's rings are billions of chunks of ice, some as small as sand, some as big as a house. Saturn is so light "
              "for its size that it would float in a big enough bath. Its moon Titan has lakes, not of water, but of methane.",
     "art": "big_saturn", "R": 76, "k": 0.342, "scale": ("earth_16", 50, 408),
     "moons": [("enceladus", "Enceladus", 1.370, 186, False), ("rhea", "Rhea", 4.518, 207, False), ("titan", "Titan", 15.945, 228, False)],
     "caption": "Rings of ice, and three of its moons"},
    {"key": "uranus", "orbit": "Uranus", "kicker": "PLANET 7", "name": "Uranus", "tagline": "The planet on its side",
     "facts": [("From the Sun", "2.9 billion km"), ("A year", "84 Earth years"), ("A day", "17 hours"), ("Moons", "more than 25")],
     "story": "Uranus spins on its side, as if something knocked it over long ago, so each pole gets 42 years of sunshine and "
              "then 42 years of night. It's an ice giant, coloured blue-green by methane. Here we're looking down on its pole.",
     "art": "big_uranus", "R": 96, "k": 0.883, "scale": ("earth_48", 46, 418),
     "moons": [("miranda", "Miranda", 1.413, 140, False), ("ariel", "Ariel", 2.520, 200, False), ("umbriel", "Umbriel", 4.144, 213, False),
               ("titania", "Titania", 8.706, 224, False), ("oberon", "Oberon", 13.46, 234, False)],
     "caption": "Its thin rings, and five moons, seen from above its pole"},
    {"key": "neptune", "orbit": "Neptune", "kicker": "PLANET 8", "name": "Neptune", "tagline": "The windiest planet",
     "facts": [("From the Sun", "4.5 billion km"), ("A year", "165 Earth years"), ("A day", "16 hours"), ("Moons", "16")],
     "story": "Neptune is the farthest planet from the Sun, and its winds are the fastest in the solar system: faster than a jet. "
              "Its big moon Triton goes round it the wrong way, and has geysers that shoot nitrogen high into the sky.",
     "art": "big_neptune", "R": 96, "k": 0.24, "scale": ("earth_50", 46, 416),
     "moons": [("proteus", "Proteus", 1.122, 150, False), ("triton", "Triton", 5.877, 218, True)],
     "caption": "Triton goes round backwards"},
    {"key": "pluto", "orbit": "Pluto", "kicker": "DWARF PLANET", "name": "Pluto", "tagline": "Small, icy and far away",
     "facts": [("From the Sun", "5.9 billion km"), ("A year", "248 Earth years"), ("A day", "6 Earth days"), ("Moons", "5")],
     "story": "Pluto was the ninth planet until 2006, when it was called a dwarf planet instead. In 2015 the New Horizons "
              "spacecraft flew past and found a huge heart-shaped plain of ice. Its moon Charon is half as wide as Pluto itself.",
     "art": "big_pluto", "R": 92, "k": 0.3,
     "moons": [("charon", "Charon", 6.387, 214, False)], "caption": "Pluto and Charon, its biggest moon"},
    {"key": "comet", "orbit": "Encke", "kicker": "COMET", "name": "Comets", "tagline": "Dirty snowballs with tails",
     "facts": [("A comet", "a few km across"), ("Its tails", "millions of km long"), ("Halley's Comet", "every 76 years"), ("Next back", "2061")],
     "story": "A comet is a ball of ice and dust from the edge of the solar system. Near the Sun its ice turns to gas and streams "
              "away in glowing tails that always point away from the Sun. Comet Encke, in the picture before, comes back every 3.3 years.",
     "art": "big_comet", "R": 0, "moons": [], "k": 0.2, "caption": "Halley's Comet: a gas tail and a dust tail"},
]
