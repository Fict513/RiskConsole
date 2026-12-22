"""Stage the expedition assets and build three original flooded city boards."""
import json
import math
import random
import shutil
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
CITIES = {
    "Oslo": (
        ["West Ridge|Holmenkollen|Voksen|Roa|Hovseter", "North Woods|Korsvoll|Tasen|Nydalen|Ullevål",
         "Groruddalen|Romsås|Grorud|Alna|Bjerke", "West Fjord|Bygdøy|Frogner|Skøyen|Aker Brygge",
         "Sentrum|Akershus|Bjørvika|Grønland|Tøyen", "East Fjord|Ekeberg|Bekkelaget|Nordstrand|Lambertseter"],
        [(-43,-17),(0,-27),(43,-18),(-44,25),(0,15),(43,27)], [(1,4),(5,8),(12,17),(19,22),(2,13),(7,16),(10,21),(6,9),(14,20)]),
    "Tokyo": (
        ["West Loop|Nerima|Nakano|Suginami|Shinjuku", "Uptown|Itabashi|Kita|Toshima|Bunkyo",
         "Sumida|Adachi|Katsushika|Arakawa|Asakusa", "South Ring|Setagaya|Shibuya|Meguro|Shinagawa",
         "Imperial Core|Chiyoda|Ginza|Minato|Tsukiji", "East Bay|Ryogoku|Edogawa|Koto|Odaiba"],
        [(-44,-21),(0,-23),(44,-21),(-44,21),(0,19),(44,21)], [(1,4),(3,6),(5,8),(7,10),(13,16),(15,18),(17,20),(2,12),(3,13),(6,16),(7,17),(11,21),(10,20)]),
    "Dubai": (
        ["Marina|Jumeirah Beach|Bluewaters|Harbour|Media City", "Palm|West Crescent|The Trunk|East Crescent|Al Sufouh",
         "Beach Road|Umm Suqeim|Al Safa|Jumeirah|Al Wasl", "Inland|Discovery Gardens|The Lakes|Barsha|Emirates Hills",
         "Downtown|Al Quoz|Business Bay|Burj Park|Trade Centre", "Creek|Al Fahidi|Deira|Al Jaddaf|Festival City"],
        [(-48,-4),(-6,-18),(36,-31),(-36,36),(6,23),(48,10)], [(1,4),(5,8),(7,10),(13,16),(17,20),(19,22),(3,12),(6,13),(7,16),(10,17),(11,20)])
}


def skyline(stream, at, city, index):
    x, z = at
    rng = random.Random(430*city+index)
    vertices, indices = [], []

    def face(points, normal):
        start = len(vertices)
        for point, uv in zip(points, ((0,0),(0,1),(1,1),(1,0))):
            vertices.append((*point, *normal, *uv))
        indices.extend(start+n for n in (0,1,2,0,2,3))

    def block(cx, cz, w, d, bottom, h, taper=1):
        roof = bottom+h
        corners = [(-w,-d),(-w,d),(w,d),(w,-d)]
        top = [(cx+a*taper, roof, cz+b*taper) for a,b in corners]
        base = [(cx+a,bottom,cz+b) for a,b in corners]
        face(top, (0,1,0))
        for i, normal in enumerate(((-1,0,0),(0,0,1),(1,0,0),(0,0,-1))):
            face([base[i],base[(i+1)%4],top[(i+1)%4],top[i]],normal)

    # Leave the central square open for troops and facilities.
    for a in range(-3,4):
        for b in range(-3,4):
            if max(abs(a),abs(b)) < 2 or abs(a)+abs(b)>5 or rng.random()<.15:
                continue
            u, v = 1.94*a, 1.94*b
            w, d = rng.uniform(.48,.79), rng.uniform(.42,.78)
            h = rng.uniform(.35,(1.3,2.8,3.2)[city])
            if a==0 and b==-2 and index in (3,9,17):
                h = (2.3,4.2,5.8)[city]
            block(u,v,w,d,0,h)
            if city==0:
                block(u,v,w+.05,d+.05,h,.38,.12)
            elif city==1:
                block(u,v,w+.08,d+.08,h,.11)
                block(u+.1,v,.25,.29,h+.11,.31)
            else:
                for j in range(3):
                    block(u,v,w*(.75-.2*j),d*(.75-.2*j),h+j*.24*h,.24*h,.8)
    stream.write(struct.pack("<3fIII3f", x,z,8.6,1,len(vertices),len(indices),x,0,z))
    for vertex in vertices:
        stream.write(struct.pack("<8f",*vertex))
    stream.write(struct.pack(f"<{len(indices)}H",*indices))


def generate(city, description, style):
    names, sites, bridges = description
    districts, routes, regions, links = [], [], [], list(bridges)
    with (BUILD / "cities" / (city+".bin")).open("wb") as out:
        out.write(struct.pack("<4sI", b"CTY1",24))
        for region, (row, (x,z)) in enumerate(zip(names,sites)):
            label, *places = row.split("|")
            regions.append(dict(name=label, bonus=2+sum((a//4==region or b//4==region) for a,b in bridges)//3))
            for j, place in enumerate(places):
                i = len(districts)
                cx, cz = x+(-9.4 if j%2==0 else 9.4), z+(-9.4 if j<2 else 9.4)
                ring = [[cx+a,cz+b] for a,b in [(-9,-5),(-6,-9),(6,-9),(9,-6),(9,6),(6,9),(-5,9),(-9,5)]]
                districts.append(dict(name=place,id=f"{city[:2].upper()}_{i}",region=region,
                                      center=[cx,cz],contours=[ring],links=[]))
                skyline(out,[cx,cz],style,i)
            links.extend((region*4+a,region*4+b) for a,b in [(0,1),(1,3),(3,2),(2,0)])
            if (region+style)%2==0:
                links.append((region*4,region*4+3))
    for a,b in links:
        districts[a]["links"].append(dict(to=b,ghost=False))
        districts[b]["links"].append(dict(to=a,ghost=False))
        routes.append({"from":a,"to":b,"start":districts[a]["center"],"end":districts[b]["center"]})
    return dict(format=1,city=city,regions=regions,districts=districts,trade_routes=routes)


def main():
    source = ROOT / "assets/expedition"
    dest = BUILD / "commanders"
    dest.mkdir(exist_ok=True)
    for path in source.glob("card*.png"):
        shutil.copyfile(path,dest/path.name)
    shutil.copytree(source / "voice",dest / "voice",dirs_exist_ok=True)
    catalog = BUILD / "boards/boards.json"
    if not catalog.exists():
        return
    (BUILD / "cities").mkdir(exist_ok=True)
    maps = [b for b in json.loads(catalog.read_text(encoding="utf-8-sig")) if b["city"] not in CITIES]
    maps.extend(generate(city,data,i) for i,(city,data) in enumerate(CITIES.items()))
    catalog.write_text(json.dumps(maps, separators=(",",":")),encoding="utf8")


if __name__ == "__main__":
    main()
