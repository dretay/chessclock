"""What the sky tells a child: each well-known constellation's picture, story and how to find it; the
planets' and the Moon's cards. (The tour shows these one at a time; anything without a card here is
just its name.)

STORIES[abbreviation] = (what it is, the story, how to find it)
"""

STORIES = {
    "UMa": ("The Great Bear",
            "Seven of its stars make the Big Dipper, a giant ladle. Long ago, people who escaped slavery in America "
            "followed the \"Drinking Gourd\" north to freedom.",
            "The two stars at the end of the Dipper's cup point to the North Star."),
    "UMi": ("The Little Bear",
            "The star at the tip of its tail is Polaris, the North Star. While every other star wheels round in the night, "
            "Polaris hardly moves, so sailors used it to find north.",
            "Follow the pointer stars of the Big Dipper's cup."),
    "Cas": ("Queen Cassiopeia",
            "A boastful queen who said she was more beautiful than the sea nymphs. As a punishment she was put in the sky "
            "on her throne, and spends half of each night upside down!",
            "Look for a big W (or M) of five stars, across the North Star from the Big Dipper."),
    "Ori": ("Orion the Hunter",
            "A giant hunter with a shield and a club. Red Betelgeuse is his shoulder, and blue-white Rigel his knee. The fuzzy "
            "patch in his sword is a nursery where new stars are being born.",
            "Find three bright stars in a short straight row: Orion's Belt."),
    "Tau": ("Taurus the Bull",
            "A charging bull with long horns. Its red eye is the star Aldebaran. On its shoulder rides the Pleiades, "
            "the Seven Sisters: a family of young stars that travel together.",
            "Follow Orion's Belt up and to the right to a red star in a V of stars."),
    "Gem": ("The Twins",
            "Castor and Pollux, twin brothers who loved each other so much they were put in the sky side by side. "
            "Their two bright heads shine next to each other.",
            "Two bright stars close together, up and to the left of Orion."),
    "CMa": ("The Big Dog",
            "Orion's hunting dog. Its collar holds Sirius, the brightest star in the whole night sky. Sirius is "
            "so bright that it twinkles in rainbow colours near the horizon.",
            "Follow Orion's Belt down and to the left to the brightest star of all."),
    "CMi": ("The Little Dog",
            "Orion's smaller dog, trotting along behind him. It is only two stars, but one of them, Procyon, is one "
            "of the brightest in the sky.",
            "To the left of Orion, below the Twins."),
    "Leo": ("Leo the Lion",
            "A lion lying down like the Sphinx. His mane is a backwards question mark of stars, with bright Regulus, "
            "\"the little king\", at its foot.",
            "Look for a backwards question mark: the lion's head and mane."),
    "Cnc": ("Cancer the Crab",
            "A small crab that pinched Hercules's toe. Its stars are faint, but in its middle is the Beehive: a swarm of "
            "stars that looks like a fuzzy cloud.",
            "Between the Twins and Leo; best on a dark night."),
    "Cyg": ("Cygnus the Swan",
            "A swan flying along the Milky Way with its long neck stretched out. It is also called the Northern Cross. "
            "Its tail star, Deneb, is a giant far brighter than our Sun.",
            "A big cross of stars high up on summer evenings."),
    "Lyr": ("The Lyre",
            "The harp of Orpheus, whose music was so beautiful that rivers stopped to listen. Its bright blue-white "
            "star Vega was the North Star 14,000 years ago, and will be again one day.",
            "Vega is one of three bright stars of the Summer Triangle: the one nearest straight up in summer."),
    "Aql": ("Aquila the Eagle",
            "An eagle that carried messages across the sky. Its bright star Altair spins so fast that it is squashed, "
            "a day there lasts only nine hours.",
            "Altair is the Summer Triangle's southern corner, between two fainter stars."),
    "Sco": ("Scorpius the Scorpion",
            "The scorpion that chased Orion. That's why they are on opposite sides of the sky: when Scorpius rises, "
            "Orion sets. Its red heart is the giant star Antares.",
            "Low in the south on summer nights: a long curved tail with a red star in the body."),
    "Sgr": ("Sagittarius the Archer",
            "A centaur with a bow aiming at the Scorpion. Its brightest stars look like a teapot, and the Milky Way "
            "rises from its spout like steam. The middle of our galaxy is just beyond it.",
            "Look for a teapot, low in the south on summer nights, left of the Scorpion."),
    "Boo": ("The Herdsman",
            "A herdsman who drives the bears round the North Star. His star Arcturus is orange, and it is old: "
            "older than our Sun.",
            "Follow the curve of the Big Dipper's handle: \"arc to Arcturus\"."),
    "Vir": ("Virgo the Maiden",
            "A young woman holding an ear of wheat, for the harvest. The wheat is the blue-white star Spica.",
            "Follow the Dipper's handle to Arcturus, then \"speed on to Spica\"."),
    "Peg": ("Pegasus the Winged Horse",
            "A flying horse that sprang from the sea foam. Four of its stars make the Great Square, a huge box in "
            "the autumn sky.",
            "Look for a giant square of four stars, high up on autumn evenings."),
    "And": ("Princess Andromeda",
            "Cassiopeia's daughter, rescued from a sea monster by Perseus. Near her is the Andromeda Galaxy: "
            "a trillion stars so far away that its light left them 2.5 million years ago.",
            "A chain of stars running from one corner of Pegasus's Square."),
    "Per": ("Perseus the Hero",
            "The hero who rescued Andromeda, riding the winged horse. Every August, shooting stars seem to fly out of "
            "him: the Perseid meteor shower.",
            "Between Cassiopeia's W and the bright star Capella."),
    "Aur": ("The Charioteer",
            "A chariot driver holding a little goat. The goat is Capella, one of the brightest stars: really "
            "two big yellow stars circling each other.",
            "A bright yellow star, high up on winter evenings, above Orion."),
    "Dra": ("Draco the Dragon",
            "A dragon that guarded golden apples. Its long body winds between the two bears, and its head is four "
            "stars in a little box.",
            "Its tail lies between the Big and Little Dippers."),
    "Her": ("Hercules",
            "The strongest hero of all, who did twelve great labours. In him is a ball of half a million stars, "
            "a globular cluster, older than the Earth.",
            "Look for a box of four stars, the Keystone, between Vega and Arcturus."),
    "CrB": ("The Northern Crown",
            "A crown of jewels given to Princess Ariadne at her wedding. It is a small half-circle of stars, "
            "like a tiara.",
            "A little arc of stars just left of Arcturus."),
    "Del": ("The Dolphin",
            "A dolphin that saved a singer from the sea. A tiny diamond of stars with a tail, it looks just like "
            "a dolphin leaping.",
            "Small and neat, just left of Altair in the Summer Triangle."),
    "Cep": ("King Cepheus",
            "Cassiopeia's husband and Andromeda's father. His stars make the shape of a house with a pointed roof, as "
            "a child draws one.",
            "Next to Cassiopeia's W, near the North Star."),
    "Ari": ("Aries the Ram",
            "A flying ram with a golden fleece, which the hero Jason sailed across the sea to find.",
            "Three stars in a short bent line, below Andromeda."),
    "Psc": ("The Fishes",
            "Two fish tied together by a long ribbon, so they would not lose each other when they swam away from a monster.",
            "A faint V of stars wrapped round the Great Square of Pegasus."),
    "Aqr": ("The Water Bearer",
            "A boy pouring water from a jar: a stream of faint stars that flows down towards the Southern Fish.",
            "Below Pegasus, on autumn evenings; it needs a dark sky."),
    "Cap": ("Capricorn the Sea Goat",
            "A goat with a fish's tail. One of the oldest constellations: people drew it 4,000 years ago.",
            "A big faint triangle like a smile, low in the south in autumn."),
    "Lib": ("The Scales",
            "A pair of weighing scales, the only constellation of the zodiac that's an object, not an animal or a person.",
            "Between Virgo's Spica and the Scorpion's red heart."),
    "Cru": ("The Southern Cross",
            "The smallest constellation, but one of the most famous. It is on the flags of Australia, New Zealand and Brazil, "
            "and its long arm points towards the south.",
            "Only seen from the south: four bright stars in a kite, next to two pointer stars."),
    "Cen": ("The Centaur",
            "Half man, half horse: the wise teacher Chiron. Its foot is Alpha Centauri, the nearest star to "
            "our Sun: its light takes four years to get here.",
            "In the southern sky: two bright pointer stars next to the Southern Cross."),
    "Car": ("The Keel",
            "The bottom of a great ship that sailed the southern sky. Its star Canopus is the second brightest of all.",
            "Far south: a very bright white star, well below Sirius."),
    "Eri": ("The River",
            "A long river of stars that winds from Orion's foot far into the south, ending at the bright star Achernar.",
            "Starts just right of Rigel, Orion's bright knee."),
    "Hya": ("The Water Snake",
            "The biggest constellation: a snake so long it takes six hours to rise all the way. Its heart is the "
            "lonely orange star Alphard.",
            "Its head is a little ring of stars below Cancer."),
    "Oph": ("The Serpent Bearer",
            "A healer holding a giant snake. He is the 13th constellation the Sun passes through each year, "
            "that most people forget about.",
            "A big house shape above the Scorpion."),
    "PsA": ("The Southern Fish",
            "A fish drinking the water poured by the Water Bearer. Its mouth is Fomalhaut, a lonely bright star in the "
            "autumn sky.",
            "The only bright star low in the south on autumn evenings."),
}

PLANETS = {
    "Mercury": "The smallest planet, and the closest to the Sun. A year there is only 88 days, so you'd have a birthday "
               "every three months! It's hard to see: always low, near sunset or sunrise.",
    "Venus": "The brightest thing in the sky after the Sun and the Moon: people call it the Evening Star or the Morning "
             "Star. It's covered in thick clouds and is the hottest planet of all.",
    "Mars": "The Red Planet: its soil is rusty, like an old bike. It has the tallest volcano we know of, three times as "
            "tall as Mount Everest, and robot rovers are exploring it right now.",
    "Jupiter": "The biggest planet: more than 1,000 Earths would fit inside. It's a ball of gas with a storm, the "
               "Great Red Spot, that's bigger than the Earth, and dozens of moons.",
    "Saturn": "The planet with the beautiful rings, made of billions of pieces of ice. Saturn is so light for its size "
              "that it would float in a giant bathtub.",
}

MOON = ("The Moon goes round the Earth once a month. It doesn't shine by itself: we see the half lit by the Sun, "
        "and as it goes round we see more or less of that half. That's why its shape changes.")
SUN_UP = "The Sun is up, so its light hides the stars, but they're all still there. This is tonight's sky, after dark."
