import json
UP = ["K...........","WK.......K..","MWK......KK.","MMWK...KKWWW","WMMWK.KWWWRW","KWMMWKWWKKWW",".KWMMWKWKKWK","..KWMKWKKKWW","...KK.K..KWW",".........KW.","..........K."]
MID = [".........K..",".........KK.","..KKKKKKKWWW",".KWWWWWWWWRW","KWMWMMWMMKWW","KWMWMMWMMKWK","KWMKWMKWMKWW","KWK.KWK.KWKW",".K...K...KWW",".........KW.","..........K."]
DOWN = ["............",".........K..",".........KK.",".......KKWWW","....KKWWWWRW","..KWWMMWKKWW",".KWMMWMWKKWK","KWMMWMWK.KWW","KWMWMWK..KWW","KWKWKK...KW.",".K.K......K."]
frames = [[r + r[::-1] for r in f] for f in (UP, MID, DOWN)]
spec = {"scale": 2, "palette": {".": None, "K": [0,0,0], "W": [255,255,255], "M": [85,85,85], "R": [255,0,170]}, "frames": frames}
json.dump(spec, open("sprites/bat.json", "w"))
