"""The achievements' icons (0.4.0): 16x16 pixel art, one per achievement, and the save states' icon
(src/game/achievement_icons.h is made from this file).

    python3 tools/art/achievement_icons.py            writes src/game/achievement_icons.h
    python3 tools/art/achievement_icons.py sheet OUT.png [scale]   every icon on one sheet, unlocked and locked

Each icon is 16 rows of 16 characters, one a pixel, from PALETTE ('.' clear). They are drawn on the port's pages
and notices three to five times their size, on a tile of their own. All of them are drawn for the port: no car,
logo, badge or picture of the game or of any make is in them.
"""
import os
import sys

PALETTE = {
    '.': None,
    'k': (16, 16, 22),      # outline
    'm': (44, 46, 56),      # near black
    'd': (78, 82, 96),      # dark grey
    'g': (140, 146, 160),   # grey
    'l': (198, 204, 214),   # light grey
    'w': (250, 250, 250),   # white
    'r': (226, 40, 44),     # red (the game's accent)
    'R': (140, 20, 26),     # dark red
    'o': (246, 140, 36),    # orange
    'y': (255, 214, 64),    # yellow, gold
    'Y': (196, 140, 20),    # dark gold
    'b': (70, 150, 246),    # blue
    'B': (30, 70, 160),     # dark blue
    'c': (130, 220, 255),   # cyan
    'n': (150, 96, 50),     # brown
    'N': (92, 58, 26),      # dark brown
    't': (240, 200, 140),   # tan
    'G': (76, 200, 90),     # green
    'e': (30, 120, 50),     # dark green
    'v': (170, 110, 230),   # violet
    's': (176, 184, 198),   # silver
    'S': (110, 118, 134),   # dark silver
    'z': (205, 127, 60),    # bronze
}

ICONS = {
    'keys_to_the_city': [
        "................",
        "....kkkkk.......",
        "...kyyyyyk......",
        "..kyywwyyyk.....",
        "..kyw..kyyk.....",
        "..kyy..kyyk.....",
        "..kyyyyyyYk.....",
        "...kyyyyYk......",
        "....kkykk.......",
        ".....kYk........",
        ".....kYkkk......",
        ".....kYyyk......",
        ".....kYkk.......",
        ".....kYkkk......",
        ".....kYyyk......",
        "......kkk.......",
    ],
    'hat_trick': [
        "................",
        "................",
        ".......kk.......",
        "......kyyk......",
        "......kyyk......",
        "..k..kyyyyk..k..",
        ".kyk.kkyykk.kyk.",
        "kyyyk.kYYk.kyyyk",
        ".kyk.kYkkYk.kyk.",
        ".kYk.kk..kk.kYk.",
        "................",
        "..kkkkkkkkkkkk..",
        "..krrkwwkrrkwk..",
        "..kwwkrrkwwkrk..",
        "..kkkkkkkkkkkk..",
        "................",
    ],
    'gold_rush': [
        "................",
        "................",
        "................",
        ".....kkkkkk.....",
        "....kywyyyYk....",
        "...kyyyyyyYYk...",
        "...kkkkkkkkkk...",
        "..kkkkkk.kkkkkk.",
        ".kywyyYk.kywyyYk",
        "kyyyyyYYkyyyyyYk",
        "kkkkkkkkkkkkkkk.",
        "kywyyyYkywyyyYk.",
        "kyyyyyYkyyyyyYk.",
        "kYYYYYYkYYYYYYk.",
        "kkkkkkkkkkkkkkk.",
        "................",
    ],
    'untouchable': [
        "................",
        "...kkkkkkkkkk...",
        ".kkkywyyyyyYkkk.",
        "kk.kywyyyyyYk.kk",
        "k..kyyyyyyyYk..k",
        "kk.kyyyyyyyYk.kk",
        ".kkkyyyyyyyYkkk.",
        "...kyyyyyyyYk...",
        "....kyyyyyYk....",
        ".....kyyyYk.....",
        "......kYYk......",
        "......kyYk......",
        ".....kkyYkk.....",
        "....kyyyyyYk....",
        "....kYYYYYYk....",
        "....kkkkkkkk....",
    ],
    'sightseer': [
        "......kkkk......",
        ".....krrrrk.....",
        "....krwrrrRk....",
        "....krrkkrRk....",
        "....krrkkrRk....",
        "....krrrrrRk....",
        ".....krrrRk.....",
        "..kkkkkrRkkkkk..",
        ".kGGGGkrRkllllk.",
        ".kGeGGGkkllgllk.",
        ".kGGGeGGlllgglk.",
        ".kGGGGGGlgllllk.",
        ".kGeGGGGllllglk.",
        ".kGGGGeGlllllgk.",
        ".kkkkkkkkkkkkkk.",
        "................",
    ],
    'city_champion': [
        "................",
        "................",
        "...k...kk...k...",
        "..kyk.kyyk.kyk..",
        "..kyk.kyyk.kyk..",
        "..kyyk.yy.kyyk..",
        "..kyyykyykyyyk..",
        "..kyyyyyyyyyyk..",
        "..kyrryybbyrryk.",
        "..kyrryybbyrryk.",
        "..kyyyyyyyyyyk..",
        "..kYYYYYYYYYYk..",
        "..kkkkkkkkkkkk..",
        "................",
        "................",
        "................",
    ],
    'silver_lining': [
        ".kkkk......kkkk.",
        ".kBbbk....krrRk.",
        "..kBbbk..krrRk..",
        "...kBbbkkrrRk...",
        "....kBbbrrRk....",
        ".....kkkkkk.....",
        "....kSSSSSSk....",
        "...kSsssssssk...",
        "..kSsswsssssSk..",
        "..kSswssssssSk..",
        "..kSssssssssSk..",
        "..kSssssssssSk..",
        "...kSssssssSk...",
        "....kSSSSSSk....",
        ".....kkkkkk.....",
        "................",
    ],
    'radar_buster': [
        "................",
        "..kkkkkkkkkk....",
        "..kdddddddddk...",
        "..kdkkkkkdddk...",
        "..kdkcccbkddk.k.",
        "..kdkcbbbkddkkrk",
        "..kdkkkkkdddkrk.",
        "..kdddddddddkk..",
        "..kkkkkkkkkkk...",
        "......kgk.......",
        "......kgk..kk...",
        "......kgk.krrk..",
        "......kgkkrrk...",
        "......kgkrrk....",
        "....kkkgkkk.....",
        "....kdddddk.....",
    ],
    'street_king': [
        "......kkkk......",
        ".....kmmmmk.....",
        "....kmkkkkmk....",
        "....kmkRRkmk....",
        "....kmkRRkmk....",
        "....kmkkkkmk....",
        "....kmkYYkmk....",
        "....kmkYYkmk....",
        "....kmkkkkmk....",
        "....kmkGGkmk....",
        "....kmkGwkmk....",
        "....kmkkkkmk....",
        ".....kmmmmk.....",
        "......kddk......",
        "......kddk......",
        "....kkkkkkkk....",
    ],
    'hot_seat': [
        "................",
        ".......k........",
        "......kok.......",
        "......kook......",
        ".....koook..k...",
        ".....koook.kok..",
        "..k.koooyok.ok..",
        ".kokooyyyookook.",
        ".kooooyyyyoooook",
        ".kooyyywwyyyook.",
        "kooyyywwwwyyyook",
        "koryywwwwwwyyrok",
        "korrywwwwwwyrrok",
        ".korrrwwwwrrrok.",
        "..kkrrrrrrrrkk..",
        "....kkkkkkkk....",
    ],
    'against_the_clock': [
        "......kkkk......",
        ".......kk.......",
        ".....kkkkkk.....",
        "...kkllllllkk...",
        "..kllllkllllgk..",
        ".kllllkkllllgk..",
        ".klllllkllllllk.",
        "kllkllllkllllkgk",
        "klllllllrkkkkllk",
        "kllllllkrllllllk",
        "kllkllllllllkllk",
        ".klllllllllllgk.",
        ".kllllllkllllgk.",
        "..kgllllllllgk..",
        "...kkggggggkk...",
        ".....kkkkkk.....",
    ],
    'on_the_list': [
        ".....kkkkkk.....",
        "..kkkkggggkkkk..",
        ".knnnkkkkkknnnk.",
        ".knwwwwwwwwwwnk.",
        ".knwkkwwwwwwwnk.",
        ".knwwwwddddwwnk.",
        ".knwkkwwwwwwwnk.",
        ".knwwwwddddwwnk.",
        ".knwkkwwwwwwkrk.",
        ".knwwwwdddwkrrk.",
        ".knwkkwwwwkrrk..",
        ".knwwwwwrkrrkk..",
        ".knwwwwwrrrkwnk.",
        ".knwwwwwwrkwwnk.",
        ".knnnnnnnnnnnnk.",
        ".kkkkkkkkkkkkkk.",
    ],
    'halfway_up': [
        "................",
        "...........kk...",
        "..........kGGk..",
        ".........kGGGGk.",
        "..........kGGk..",
        "..........kGGk..",
        "..........kkkk..",
        "........kkkdddk.",
        "........kdddddk.",
        ".....kkkkdddddk.",
        ".....kdddddddddk",
        "..kkkkdddddddddk",
        "..kddddddddddddk",
        "kkkddddddddddddk",
        "kddddddddddddddk",
        "kkkkkkkkkkkkkkkk",
    ],
    'top_of_fairhaven': [
        ".......kk.......",
        "......kyyk......",
        "....kkkyykkk....",
        "....kyyyyyyk....",
        ".....kyyyyk.....",
        ".....kykkyk.....",
        ".....kk..kk.....",
        "...........kk...",
        ".kk....kk..kdk..",
        ".kdk..kddk.kdk..",
        ".kdkkkkddkkkdkk.",
        ".kdkdkkdykkkdydk",
        "kdydkdkdddkdddyk",
        "kddddkdkdddkdddk",
        "kdyddddddyddddyk",
        "kkkkkkkkkkkkkkkk",
    ],
    'sideways': [
        "................",
        "......kkkkk.....",
        "....kkmmmmmkk...",
        "...kmmdmdmdmmk..",
        "..kmmdkkkkkdmmk.",
        "..kmdklllllkdmk.",
        ".kmmkllgggllkmmk",
        ".kmdklgdddglkdmk",
        ".kmmklgdddglkmmk",
        ".kmdkllgggllkdmk",
        "..kmmklllllkmmk.",
        "..kmmdkkkkkdmmk.",
        "...kmmdmdmdmmk.l",
        "....kkmmmmmkk.ll",
        "......kkkkk..lwl",
        "...........lllw.",
    ],
    'smoke_show': [
        "................",
        "................",
        "......kkkk......",
        ".....klwwlk.....",
        "...kkwwwwwlkk...",
        "..klwwwwwwwwlk..",
        "..kwwwlwwwwwwlk.",
        ".kkwwwwwwwlwwlk.",
        "kllwwwwwwwwwwwlk",
        "klwwlwwwwwwwlwlk",
        "kllwwwwwlwwwwllk",
        ".klllwwwwwwwlllk",
        "..kgllllllllglk.",
        "...kkgggggggkk..",
        ".....kkkkkkk....",
        "................",
    ],
    'rubber_burner': [
        "....k......k....",
        "...kok....kok...",
        "...kook..kyok...",
        "..koyokkkoyyok..",
        "..kmmmmmmmmmmk..",
        ".kmmdkkkkkkdmmk.",
        ".kmdklllllllkmk.",
        "kmmklggggggglkmk",
        "kmdklgdddddglkdk",
        "kmmklgdddddglkmk",
        "kmdklggggggglkdk",
        ".kmdklllllllkmk.",
        ".kmmdkkkkkkdmmk.",
        "..kmmmmmmmmmmk..",
        "...kkkkkkkkkk...",
        "................",
    ],
    'long_slide': [
        "................",
        "..........kkkk..",
        ".........koooo k",
        "........koooook.",
        ".......kook.kk..",
        "......kook......",
        ".....kook.......",
        "....kook........",
        "...kook.........",
        "..koook.........",
        ".koooook........",
        "kooooooook......",
        ".kkkkkkkkk......",
        "................",
        "..mm.mm.mm.mm...",
        "................",
    ],
    'frequent_flyer': [
        "................",
        "................",
        ".............kk.",
        "...........kkwk.",
        ".........kkwwk..",
        ".......kkwwwlk..",
        ".....kkwwwwlk...",
        "...kkwwwwwlgk...",
        ".kkwwwwwwlgk....",
        "kkkkkkwwlggk....",
        ".....kwwlgk.....",
        ".....kwlgk......",
        "......klgk......",
        "......kgk.......",
        "......kk........",
        "................",
    ],
    'big_air': [
        "................",
        "......kkkkkk....",
        "....kkrrrrrrkk..",
        "...krrrkcckrrrk.",
        "..krrrkcccckrrrk",
        "..krrrrrrrrrrrk.",
        "...kmkkkkkkkmk..",
        "..kmdmk....kmdmk",
        "...kmk......kmk.",
        "................",
        ".l...l...l......",
        "...........kkkkk",
        ".........kkdddd.",
        ".......kkddddd..",
        ".....kkdddddd...",
        "kkkkkkkkkkkkkkkk",
    ],
    'speedometer': [
        "................",
        "....kkkkkkkk....",
        "..kkmmmmmmmmkk..",
        ".kmmwmmwmmrmmmk.",
        ".kmwmmmmmmmrmmk.",
        "kmmmmmmmmmkrrmmk",
        "kmwmmmmmmkrrmmmk",
        "kmmmmmmmkrrmmmrk",
        "kmmmmmmkrrmmmmrk",
        "kmwmmmllrmmmmmmk",
        "kmmmmmlllmmmmmmk",
        ".kmmmmmlmmmmmmk.",
        "..kkkkkkkkkkkk..",
        "................",
        "................",
        "................",
    ],
    'badge_breaker': [
        "................",
        ".......kk.......",
        "......kyyk......",
        "..kkkkyyyykkkk..",
        "..kyyyyyyyyyyk..",
        "...kyykkkkyyk...",
        "...kyykBBkyyk...",
        "..kyyykBBkk.k...",
        "..kyyyykkk.k....",
        ".kyyyyyyk.k.....",
        ".kyyyyykk.kyk...",
        "kyyykkk.k.kyyyk.",
        "kykk....k..kkyyk",
        "kk.....k.....kyk",
        "...............k",
        "................",
    ],
    'precinct_nightmare': [
        "................",
        "..k..........k..",
        "...k........k...",
        "..k..........k..",
        "....kkkkkkkk....",
        "...kbbbkkrrrk...",
        "..kbcbbkkrwrrk..",
        "..kbbbbkkrrrrk..",
        "..kkkkkkkkkkkk..",
        "..kmmmmmmmmmmk..",
        "..kkkkkkkkkkkk..",
        "................",
        "..k..........k..",
        "...k........k...",
        "..k..........k..",
        "................",
    ],
    'nitro_finish': [
        "......kkkk......",
        "......kggk......",
        ".....kkkkkk.....",
        "....kbbbbbbk....",
        "...kbcbbbbbBk...",
        "...kbcbbbbbBk...",
        "...kbcwwwwbBk...",
        "...kbcwkkwbBk...",
        "...kbcwkwwbBk...",
        "...kbcwwwwbBk...",
        "...kbcbbbbbBk...",
        "...kbbbbbbbBk...",
        "....kkkkkkkk....",
        "....kokyyok.....",
        ".....kooyk......",
        "......kok.......",
    ],
    'not_a_scratch': [
        "................",
        "..kkkkkkkkkkkk..",
        "..kssssssssssk..",
        "..kswssssbbbSk..",
        "..kswssssbbbSk..",
        "..ksssssbbbbSk..",
        "..ksssssbbbbSk..",
        "..kkkkkkkkkkkk..",
        "..kbbbbkssssSk..",
        "...kbbbksssSk...",
        "...kbbbksssSk...",
        "....kbbkssSk....",
        ".....kbkssk.....",
        "......kkkk......",
        "................",
        "................",
    ],
    'ad_blocker': [
        "................",
        "kkkkkkkkkkkkkkk.",
        "kwwwwwkk.kwwwwk.",
        "kwrrwwk.kwwbbwk.",
        "kwrrwk..kwbbbwk.",
        "kwwwwk.kwwwwwwk.",
        "kwwwwkk.kwwwwwk.",
        "kkkkkk..kkkkkkk.",
        "...kdk...kdk....",
        "...kdk...kdk....",
        "...kdk...kdk..k.",
        "...kdk...kdk.k..",
        "...kdk.k.kdk....",
        "...kdkk.kkdk.k..",
        ".kkkkkkkkkkkkk..",
        "................",
    ],
    'growing_garage': [
        "................",
        ".......kk.......",
        ".....kkrrkk.....",
        "...kkrrrrrrkk...",
        ".kkrrrrrrrrrrkk.",
        "krrrrrrrrrrrrrrk",
        "kkkkkkkkkkkkkkkk",
        ".kdkkkkkkkkkkdk.",
        ".kdkllllllllkdk.",
        ".kdkkkkkkkkkkdk.",
        ".kdkllllllllkdk.",
        ".kdkkkkkkkkkkdk.",
        ".kdkllllllllkdk.",
        ".kdkkkkkkkkkkdk.",
        ".kdkllllllllkdk.",
        ".kkkkkkkkkkkkkk.",
    ],
    'collector': [
        "............k...",
        "...........kyk..",
        "..........kyyyk.",
        "...........kyk..",
        "................",
        ".....kkkkkk.....",
        "...kkbbbbbbkk...",
        "..kbbkcckcckbk..",
        ".kbbbkcckcckbbk.",
        "kbbbbbbbbbbbbbbk",
        "kbwbbbbbbbbbbbrk",
        "kbbbbbbbbbbbbbbk",
        "kkmmkkkkkkkmmkkk",
        ".kmdmk....kmdmk.",
        "..kmk......kmk..",
        "................",
    ],
    'showroom': [
        "..y..........y..",
        "...y........y...",
        "....y......y....",
        ".....kkkkkk.....",
        "...kkrrrrrrkk...",
        "..krrkcckcckrk..",
        ".krrrkcckcckrrk.",
        "krrrrrrrrrrrrrrk",
        "krwrrrrrrrrrrryk",
        "kkmmkkkkkkkmmkkk",
        ".kmdmk....kmdmk.",
        "..kmk......kmk..",
        ".kkkkkkkkkkkkkk.",
        "kllllllllllllllk",
        ".kggggggggggggk.",
        "..kkkkkkkkkkkk..",
    ],
    'fresh_paint': [
        "................",
        ".....kkk.....v..",
        "....kgggk...v.v.",
        ".....kkk..v..v..",
        "....kdddk...v.v.",
        "...kkkkkkk.v..v.",
        "...kvvvvvk..v...",
        "...kvwvvvk......",
        "...kvwvvvk......",
        "...kkkkkkk......",
        "...kllllgk......",
        "...kllllgk......",
        "...kllllgk......",
        "...kllllgk......",
        "...kkkkkkk......",
        "................",
    ],
    'tuned_in': [
        "................",
        "..kkk...........",
        ".kllk...........",
        "kllk..k.........",
        "kgk..kgk........",
        "kgkkkggk........",
        ".kgggggk........",
        "..kkkggk........",
        ".....kggk.......",
        "......kggk......",
        ".......kggk.....",
        "........kggk....",
        ".........kggkk..",
        "..........kgggk.",
        "...........kgggk",
        "............kkk.",
    ],
    'full_set': [
        "................",
        ".kkkkkkkkkkkkkk.",
        ".krrkbbkyykGGkk.",
        ".krrkbbkyykGGk..",
        ".kkkkkkkkkkkkkk.",
        ".kooksskvvkllk..",
        ".kooksskvvkllk..",
        ".kkkkkkkkkkkkkk.",
        ".kccknnkGGkkk...",
        ".kccknnkGGk..kk.",
        ".kkkkkkkkkk.kGGk",
        "...........kGGk.",
        "......kk..kGGk..",
        "......kGkkGGk...",
        ".......kGGGk....",
        "........kkk.....",
    ],
    'crumple_zone': [
        "................",
        "...k....k....k..",
        "....k..kyk..k...",
        "..k..kkyyyk..k..",
        "...kkyyoyyykk...",
        "..kyyyoooyyyk...",
        ".kyyoorrroyyykk.",
        "kkyoorrwrrooyyk.",
        "..kyoorrrooyyk..",
        "..kyyyooooyyk...",
        "...kkyyyyykk.k..",
        "..k..kkyykk..k..",
        "...k...kk...k...",
        "................",
        "................",
        "................",
    ],
    'nitro_junkie': [
        "................",
        "................",
        "................",
        "kkkkk...........",
        "kdddkkk..c..c...",
        "kdgddddkcbcbbc..",
        "kdgddddkbbbbbbcc",
        "kdgddddkcwwwbbbc",
        "kdgddddkbbbbbbcc",
        "kdddkkk.cbcbbc..",
        "kkkkk....c..c...",
        "................",
        "................",
        "................",
        "................",
        "................",
    ],
    'steady_hands': [
        "................",
        ".kk..........kk.",
        "kGk..kkkkkk..kGk",
        "kGGkklllllllkGGk",
        ".kklllkkkkllllk.",
        ".kllkk....kklkk.",
        "kllk........klk.",
        "kllk........kllk",
        "kllkkkkkkkkkkllk",
        "klllllllkkllllgk",
        "kllk..klllk.kllk",
        ".klk..kllgk.klk.",
        ".kllk.kllgk.kgk.",
        "..kllkkllgkkgk..",
        "...kkllllggkk...",
        ".....kkkkkk.....",
    ],
    'second_chance': [
        "................",
        ".....kkkkkk.....",
        "...kkbbbbbbkk...",
        "..kbbkkkkkkbbk..",
        ".kbbk......kbbk.",
        ".kbk........kbk.",
        "kbbk.........kk.",
        "kbk.............",
        "kbk.....kkkkkk..",
        "kbbk.....kbbbbk.",
        ".kbk......kbbbk.",
        ".kbbk....kbbkbk.",
        "..kbbkkkkbbk.kk.",
        "...kkbbbbbkk....",
        ".....kkkkkk.....",
        "................",
    ],
    'mixtape': [
        "................",
        "................",
        "kkkkkkkkkkkkkkkk",
        "kmmmmmmmmmmmmmmk",
        "kmkkkkkkkkkkkkmk",
        "kmkrrrrrrrrrrkmk",
        "kmklkkkllkkklkmk",
        "kmklkwkllkwklkmk",
        "kmklkkkllkkklkmk",
        "kmkrrrrrrrrrrkmk",
        "kmkkkkkkkkkkkkmk",
        "kmmmkkkkkkkkmmmk",
        "kmmkdkdkdkdkdmmk",
        "kkkkkkkkkkkkkkkk",
        "................",
        "................",
    ],
    'long_haul': [
        "................",
        ".....k..k.......",
        "....k..k........",
        ".....k..k.......",
        "....k..k........",
        "................",
        "..kkkkkkkkkk....",
        "..kwwwwwwwwkkk..",
        "..knnnnnnnnk.kk.",
        "..kwwwwwwwwk..k.",
        "..kwwwwwwwwk.kk.",
        "..kwwwwwwwwkkk..",
        "...kwwwwwwk.....",
        "....kkkkkk......",
        ".kkkkkkkkkkkkk..",
        "................",
    ],
    # The save states' sign (the pause menu's SAVE STATES button, the page's title).
    'save_states': [
        "................",
        ".kkkkkkkkkkkkk..",
        ".kmmkllllllkmmk.",
        ".kmmkllllldkmmk.",
        ".kmmklllllldkmk.",
        ".kmmkkkkkkkkmmk.",
        ".kmmmmmmmmmmmmk.",
        ".kmmkkkkkkkkmmk.",
        ".kmkwwwwwwwwkmk.",
        ".kmkwrrrrrrwkmk.",
        ".kmkwwwwwwwwkmk.",
        ".kmkwrrrrwwwkmk.",
        ".kmkwwwwwwwwkmk.",
        ".kkkkkkkkkkkkkk.",
        "................",
        "................",
    ],
    # The pause menu's SAVE STATES button: in the style of the game's own
    # buttons' signs (a dark box with a white symbol), drawn over its "?".
    'pause_states': [
        "................",
        ".mmmmmmmmmmmmmm.",
        "mmmmmmmmmmmmmmmm",
        "mmmwwwwwwwwwmmmm",
        "mmmwmmwwwwmwwmmm",
        "mmmwmmwwwwmwwwmm",
        "mmmwmmmmmmmwwwmm",
        "mmmwwwwwwwwwwwmm",
        "mmmwwmmmmmmmwwmm",
        "mmmwwmwwwwwmwwmm",
        "mmmwwmmmmmmmwwmm",
        "mmmwwmwwwwwmwwmm",
        "mmmwwwwwwwwwwwmm",
        "mmmmmmmmmmmmmmmm",
        ".mmmmmmmmmmmmmm.",
        "................",
    ],
}

ORDER = list(ICONS)


def grid(name):
    rows = ICONS[name]
    assert len(rows) == 16, (name, len(rows))
    for r in rows:
        assert len(r) == 16, (name, r, len(r))
        for ch in r:
            assert ch in PALETTE or ch == ' ', (name, ch)
    return [r.replace(' ', '.') for r in rows]


def write_header(path):
    keys = [k for k in PALETTE if k != '.']
    index = {k: i + 1 for i, k in enumerate(keys)}
    out = []
    out.append('#pragma once')
    out.append('// The achievements\' icons and the save states\' sign: 16x16 pixel art, a palette index a pixel')
    out.append('// (0 clear). Made by tools/art/achievement_icons.py from its drawings: change them there and run')
    out.append('// it again.')
    out.append('#include <cstdint>')
    out.append('')
    out.append('namespace game::icons {')
    out.append('')
    out.append('// the palette, red in the low byte; [0] clear')
    cols = ['0x00000000u']
    for k in keys:
        r, g, b = PALETTE[k]
        cols.append('0xFF%02X%02X%02Xu' % (b, g, r))
    out.append('constexpr uint32_t kPalette[%d] = {' % len(cols))
    for i in range(0, len(cols), 8):
        out.append('    ' + ', '.join(cols[i:i + 8]) + ',')
    out.append('};')
    out.append('')
    out.append('struct Icon {')
    out.append('    const char* id;')
    out.append('    uint8_t px[256];')
    out.append('};')
    out.append('')
    out.append('constexpr Icon kIcons[] = {')
    for name in ORDER:
        g = grid(name)
        vals = [index[ch] if ch != '.' else 0 for row in g for ch in row]
        out.append('    {"%s", {' % name)
        for r in range(16):
            out.append('        ' + ','.join(str(v) for v in vals[r * 16:(r + 1) * 16]) + ',')
        out.append('    }},')
    out.append('};')
    out.append('')
    out.append('}  // namespace game::icons')
    open(path, 'w').write('\n'.join(out) + '\n')


def render(name, scale, locked=False):
    from PIL import Image
    im = Image.new('RGBA', (16 * scale, 16 * scale), (0, 0, 0, 0))
    px = im.load()
    for y, row in enumerate(grid(name)):
        for x, ch in enumerate(row):
            c = PALETTE[ch]
            if c is None:
                continue
            if locked:
                l = int(0.3 * c[0] + 0.59 * c[1] + 0.11 * c[2])
                l = int(l * 0.55 + 20)
                c = (l, l, l)
            for dy in range(scale):
                for dx in range(scale):
                    px[x * scale + dx, y * scale + dy] = c + (255,)
    return im


def sheet(path, scale=4):
    from PIL import Image
    n = len(ORDER)
    cols = 10
    rows = (n + cols - 1) // cols
    cell = 16 * scale + 12
    im = Image.new('RGBA', (cols * cell * 2 + 20, rows * cell + 8), (40, 44, 52, 255))
    for i, name in enumerate(ORDER):
        x, y = (i % cols) * cell + 6, (i // cols) * cell + 6
        im.alpha_composite(render(name, scale), (x, y))
        im.alpha_composite(render(name, scale, True), (x + cols * cell + 20, y))
    im.convert('RGB').save(path)


if __name__ == '__main__':
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    if len(sys.argv) > 1 and sys.argv[1] == 'sheet':
        sheet(sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 4)
    else:
        for name in ORDER:
            grid(name)
        write_header(os.path.join(root, 'src', 'game', 'achievement_icons.h'))
        print('%d icons' % len(ORDER))
