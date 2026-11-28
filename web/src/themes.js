// Character catalog used by the selection screen and the game.
// Each character has a stable id, display name and emoji symbol.
export const THEMES = {
  "Cars": [
    ["mcqueen", "Lightning McQueen", "🏎️"],
    ["mater", "Tow Mater", "🛻"],
    ["sally", "Sally", "🚙"],
    ["doc", "Doc Hudson", "🚘"],
    ["sheriff", "Sheriff", "🚓"],
    ["ramone", "Ramone", "🎨"],
    ["flo", "Flo", "⛽"],
    ["filmore", "Fillmore", "🚐"],
    ["sarge", "Sarge", "🪖"],
    ["luigi_car", "Luigi", "🚗"],
    ["guido", "Guido", "🔧"],
    ["mack", "Mack", "🚛"],
    ["the_king", "The King", "🏆"],
    ["chick_hicks", "Chick Hicks", "🏁"],
    ["francesco", "Francesco", "🔥"],
    ["cruz", "Cruz Ramirez", "💛"],
    ["storm", "Jackson Storm", "⚡"]
  ],
  "Anime Legends": [
    ["naruto", "Naruto", "🍥"],
    ["luffy", "Luffy", "👒"],
    ["goku", "Goku", "🐉"],
    ["sailor", "Sailor Moon", "🌙"],
    ["ichigo", "Ichigo", "🗡️"],
    ["asta", "Asta", "🍀"],
    ["deku", "Deku", "💚"],
    ["gojo", "Gojo", "🔵"],
    ["anya", "Anya", "🥜"],
    ["edward", "Edward", "⚙️"],
    ["levi", "Levi", "🪽"],
    ["totoro", "Totoro", "🌳"],
    ["eren", "Eren", "🗝️"],
    ["tanjiro", "Tanjiro", "⚔️"],
    ["nezuko", "Nezuko", "🎋"],
    ["saitama", "Saitama", "🥊"]
  ],
  "Gaming Champions": [
    ["mario", "Mario", "🍄"],
    ["luigi", "Luigi", "🟢"],
    ["link", "Link", "🧝"],
    ["kirby", "Kirby", "🌸"],
    ["sonic", "Sonic", "💨"],
    ["pikachu", "Pikachu", "🔋"],
    ["steve", "Steve", "⛏️"],
    ["kratos", "Kratos", "🪓"],
    ["lara", "Lara", "🏹"],
    ["pacman", "Pac-Man", "🟡"],
    ["yoshi", "Yoshi", "🦖"],
    ["samus", "Samus", "🚀"],
    ["dk", "Donkey Kong", "🍌"],
    ["chief", "Master Chief", "🛡️"],
    ["megaman", "Mega Man", "🔷"],
    ["ryu", "Ryu", "🥋"],
    ["zelda", "Zelda", "🕊️"]
  ],
  "Cartoon Classics": [
    ["spongebob", "SpongeBob", "🧽"],
    ["patrick", "Patrick", "⭐"],
    ["tom", "Tom", "🐱"],
    ["jerry", "Jerry", "🧀"],
    ["mickey", "Mickey", "🐭"],
    ["donald", "Donald", "🦆"],
    ["bugs", "Bugs Bunny", "🥕"],
    ["scooby", "Scooby", "🐶"],
    ["shaggy", "Shaggy", "🍕"],
    ["popeye", "Popeye", "💪"],
    ["garfield", "Garfield", "🐈"],
    ["dora", "Dora", "🎒"],
    ["dexter", "Dexter", "🧪"],
    ["courage", "Courage", "🐕"],
    ["homer", "Homer", "🍩"],
    ["winnie", "Winnie", "🍯"],
    ["tweety", "Tweety", "🐥"]
  ],
  "Superheroes": [
    ["spiderman", "Spider-Man", "🕷️"],
    ["ironman", "Iron Man", "🤖"],
    ["thor", "Thor", "🔨"],
    ["batman", "Batman", "🦇"],
    ["superman", "Superman", "🦸"],
    ["wonder", "Wonder Woman", "👑"],
    ["flash", "The Flash", "🏃"],
    ["hulk", "Hulk", "👊"],
    ["panther", "Black Panther", "🐾"],
    ["strange", "Doctor Strange", "🔮"],
    ["captain", "Captain America", "🎖️"],
    ["antman", "Ant-Man", "🐜"],
    ["wolverine", "Wolverine", "🐺"],
    ["deadpool", "Deadpool", "💣"],
    ["hawkeye", "Hawkeye", "🎯"],
    ["aquaman", "Aquaman", "🔱"],
    ["lantern", "Green Lantern", "💍"]
  ]
};

// Flattens all characters across all 5 themes into a single flat array.
export function getAllCharacters() {
  return Object.entries(THEMES).flatMap(([theme, characters]) =>
    characters.map(([id, name, emoji]) => ({ id, name, emoji, theme }))
  );
}
