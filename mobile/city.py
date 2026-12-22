"""Pack the native CTY1 and FAC1 meshes for offline WebView use."""

import base64
import json
import math
import re
import struct
from pathlib import Path


MODELS = ("MilitaryBase", "BroadcastTower", "MissileBase", "TownHall")
VERTEX = struct.Struct("<3h3bBBB2h")


def encoded(blob):
    return base64.b64encode(blob).decode("ascii")


def miniature(armor):
    """Compact field_units.inl silhouettes for high zoom. Tags 4/5 are fixed/team paint."""
    vertices, indices = bytearray(), []

    def box(x, y, z, w, h, d, shade, team=False):
        for axis in range(3):
            for sign in (-1, 1):
                start = len(vertices) // VERTEX.size
                normal = [0, 0, 0]
                normal[axis] = 127 * sign
                for a, b in ((-1, -1), (-1, 1), (1, 1), (1, -1)):
                    corner = [0, 0, 0]
                    corner[axis] = sign
                    corner[(axis+1) % 3], corner[(axis+2) % 3] = a, b
                    point = [round((p + s * size / 2) * 256)
                             for p, s, size in zip((x, y, z), corner, (w, h, d))]
                    vertices.extend(VERTEX.pack(*point, *normal, 0, shade, 5 if team else 4, 0, 0))
                indices.extend(start+i for i in (0, 1, 2, 2, 3, 0))

    for side in (-1, 1):
        if armor:
            box(side*.39, .16, 0, .24, .27, 1.36, 40)
            box(side*.38, .31, 0, .3, .095, 1.44, 86)
            for i in range(-3, 4):
                box(side*.495, .14, i*.182, .045, .15, .136, 95)
        else:
            box(side*.079, .256, 0, .121, .36, .148, 145, True)
            box(side*.079, .076, .027, .135, .15, .211, 48)
            box(side*.19, .675, .018, .106, .169, .142, 255, True)
            box(side*.168, .611, .135, .105, .102, .227, 82)
    if armor:
        box(0, .31, 0, .65, .22, 1.36, 178, True)
        box(0, .50, -.07, .74, .24, .89, 242, True)
        box(0, .66, -.13, .34, .08, .34, 80)
        box(0, .564, .727, .098, .09, .93, 49)
        box(0, .565, 1.15, .135, .125, .19, 85)
        box(.21, .696, -.24, .065, .079, .125, 255)
    else:
        box(0, .569, 0, .295, .347, .208, 218, True)
        box(0, .625, -.133, .254, .29, .141, 68)
        box(0, .853, .02, .195, .195, .194, 158)
        box(0, .881, .116, .212, .066, .025, 30)
        box(0, .98, .01, .3, .145, .315, 255, True)
        box(.128, .694, .237, .089, .125, .472, 38)
        box(.128, .714, .545, .056, .062, .288, 58)
    return [encoded(vertices), encoded(struct.pack(f"<{len(indices)}H", *indices))]


def write(www, key, value):
    # A local script works in both file-based WebViews without granting fetch()
    # access to the rest of the filesystem. Only the selected map is loaded.
    path = www / f"city_{key}.js"
    path.write_text("document.currentScript.payload=" + json.dumps(
        value, separators=(",", ":"), allow_nan=False) + ";\n", encoding="ascii")


def read(stream, fmt):
    layout = struct.Struct("<" + fmt)
    return layout.unpack(stream.read(layout.size))


def parcels(vertices, indices):
    # The CTY1 street meshes contain bevel gaps between roofs and walls.
    # Match complete native parcel / cornerLot fans before welding columns.
    result = {}
    offset = 0
    while offset < len(indices):
        start = indices[offset]
        offset += 3
        level = vertices[start][1]
        if not .24 <= level <= 4.81:
            continue
        count = 0
        for v in vertices[start:start+7]:
            if v[4] < .99 or abs(v[1] - level) > .01:
                break
            count += 1
        stop = start+5*count
        if not 3 <= count <= 6 or stop > len(vertices):
            continue
        wall = offset-3+3*(count-2)
        end = wall+6*count
        if end > len(indices) or any(indices[wall+j] != start+count+4*(j//6)+(0,2,1,3,1,2)[j%6]
                                     for j in range(6*count)):
            continue
        if any(abs(v[4]) > .05 or min(abs(v[1]), abs(v[1]-level)) > .09
               for v in vertices[start+count:stop]):
            continue
        result[start] = count
        offset = end
    return result


def cap(vertices, indices, tags, tag, points, peak):
    # Use face normals for small, flat-shaded roofs and tree crowns.
    for a, b in zip(points, points[1:]+points[:1]):
        x, y, z = (b[j]-a[j] for j in range(3))
        u, v, w = (peak[j]-a[j] for j in range(3))
        normal = [y*w-z*v, z*u-x*w, x*v-y*u]
        length = math.hypot(*normal)
        if length < .0001:
            continue
        for point in (a, b, peak):
            tags[len(vertices)] = tag
            indices.append(len(vertices))
            vertices.append([*point, *(t/length for t in normal), 0, 0])


def lots(vertices, indices, anchor, radii):
    # Same clearance rule as CityScene::aroundSite. Merge UV seams and roof
    # vertices by the XZ column so facilities replace whole buildings.
    x, z, radius = anchor
    parent = list(range(len(vertices)))
    footprints = parcels(vertices, indices)
    columns = {}

    def root(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    for i, v in enumerate(vertices):
        parent[i] = columns.setdefault((round(v[0], 3), round(v[2], 3)), i)
    for start, count in footprints.items():
        for i in range(start+1, start+5*count):
            parent[root(i)] = root(start)
    for i in range(0, len(indices), 3):
        a, b, c = indices[i:i+3]
        parent[root(b)] = root(a)
        parent[root(c)] = root(a)
    groups = {}
    for i in range(len(vertices)):
        groups.setdefault(root(i), []).append(i)
    tags = {}
    for group in groups.values():
        xs = [vertices[i][0] for i in group]
        zs = [vertices[i][2] for i in group]
        left, right, top, bottom = min(xs), max(xs), min(zs), max(zs)
        cx, cz = (left + right) / 2, (top + bottom) / 2
        distance = math.hypot(max(left-x, x-right, 0), max(top-z, z-bottom, 0))
        mask = sum(1 << i for i, r in enumerate(radii)
                   if distance <= min(.8 * radius, r) + min(.24, .1 * radius))
        # Recess regular lots to leave room for streets. Preserve authored
        # landmarks and their spires, bridges and domes at the original scale.
        seed = (round(cx * 128) * 0x85ebca6b ^ round(cz * 128) * 0xc2b2ae35) & 0xffffffff
        seed = (seed ^ (seed >> 16)) & 255
        start = group[0]
        count = footprints.get(start)
        simple = len(group) == 5*count if count else len(group) == 31
        tree = simple and count and seed % 8 == 1 and vertices[start][1] < 2.5
        for i in group:
            v = vertices[i]
            if simple:
                factor = .13 if tree else .68 + .03 * (seed % 5)
                v[0] = cx + (v[0] - cx) * factor
                v[2] = cz + (v[2] - cz) * factor
                if tree:
                    v[1] = .6 if v[1] > .1 else 0
                else:
                    v[1] *= .62 + .04 * (seed % 6)
            tags[i] = (mask, seed, int(simple))
        if tree:
            r = min(.49, .46 * max(right-left, bottom-top))
            ring = [(cx+r*math.cos(-j*math.pi/3), .74, cz+r*math.sin(-j*math.pi/3)) for j in range(6)]
            cap(vertices, indices, tags, (mask, seed, 3), ring, (cx, 1.35+.045*(seed%10), cz))
            cap(vertices, indices, tags, (mask, seed, 3), ring[::-1], (cx, .34, cz))
        elif count and simple and seed % 3 != 0:
            corners = [vertices[start+i][:3] for i in (0,*range(2,count),1)]
            peak = vertices[start][1]+min(.38, .26*min(right-left, bottom-top))
            cap(vertices, indices, tags, (mask, seed, 2), corners, (cx, peak, cz))
    return tags


def parts(stream, anchor=None, radii=None):
    count, = read(stream, "I")
    if not 1 <= count <= 64:
        raise ValueError("Bad model group size")
    result = []
    for _ in range(count):
        n, length, px, py, pz = read(stream, "II3f")
        if not 1 <= n <= 65535 or not 1 <= length <= 1000000 or length % 3:
            raise ValueError("Bad mesh length")
        vertices = []
        for _ in range(n):
            x, y, z, *attrs = read(stream, "8f")
            vertices.append([x+px, y+py, z+pz, *attrs])
        raw = stream.read(2 * length)
        indices = list(struct.unpack(f"<{length}H", raw))
        if max(indices) >= n:
            raise ValueError("Invalid triangle")
        tags = lots(vertices, indices, anchor, radii) if anchor else {}
        if len(vertices) > 65535:
            raise ValueError("Mobile mesh exceeds the 16-bit vertex limit")
        if length != len(indices):
            raw = struct.pack(f"<{len(indices)}H", *indices)
        packed = bytearray()
        for i, (x, y, z, nx, ny, nz, u, v) in enumerate(vertices):
            packed.extend(VERTEX.pack(round(x*256), round(y*256), round(z*256),
                                      round(nx*127), round(ny*127), round(nz*127),
                                      *tags.get(i, (0, 0, 0)),
                                      round(u*8192), round(v*8192)))
        result.append([encoded(packed), encoded(raw)])
    return result


def roof_details(parts_list):
    """A separately installable layer of rooftop radio masts and solar panels."""
    roofs = {}
    for vb, _ in parts_list:
        for x,y,z,_,ny,_,_,_,tag,_,_ in VERTEX.iter_unpack(base64.b64decode(vb)):
            if ny < 120 or y < 145 or tag == 3:
                continue
            key = x//650,z//650
            if key not in roofs or y>roofs[key][1]:
                roofs[key]=(x,y,z)
    vertices, indices = bytearray(), []

    def prism(x,y,z,w,h,d,shade):
        for axis in range(3):
            for sign in (-1,1):
                start=len(vertices)//VERTEX.size
                normal=[0]*3
                normal[axis]=127*sign
                for a,b in ((-1,-1),(-1,1),(1,1),(1,-1)):
                    point=[x,y,z]
                    for dim,k in enumerate((sign,a,b)):
                        coord=(axis+dim)%3
                        point[coord]+=k*(w,h,d)[coord]
                    vertices.extend(VERTEX.pack(*point,*normal,0,shade,4,0,0))
                indices.extend(start+i for i in (0,1,2,2,3,0))

    for j,(x,y,z) in enumerate(sorted(roofs.values(),key=lambda xyz:-xyz[1])[:12]):
        if j%3:
            prism(x,y+15,z,9,18,9,120)
            for side in (-1,1):
                prism(x+side*34,y+35,z,32,3,38,65)
                prism(x+side*34,y+39,z,1,1,38,175)
        else:
            prism(x,y+79,z,4,83,4,165)
            prism(x,y+164,z,7,7,7,240)
            prism(x,y+117,z,38,3,4,185)
    if not vertices:
        raise ValueError("No rooftop geometry found")
    return [encoded(vertices),encoded(struct.pack(f"<{len(indices)}H",*indices))]


def build(root, www):
    folder = root / "build/cities"
    boards = json.loads((root / "build/boards/boards.json").read_text(encoding="utf-8-sig"))
    www.mkdir(parents=True, exist_ok=True)
    models, radii = [], []
    with (folder / "facilities.bin").open("rb") as stream:
        if stream.read(4) != b"FAC1":
            raise ValueError("Invalid facilities.bin")
        for name in MODELS:
            radius, height = read(stream, "2f")
            if not (0 < radius < 32 and 0 < height < 32):
                raise ValueError("Invalid model size")
            radii.append(radius)
            models.append([radius, height, parts(stream)])
            if name == "BroadcastTower":
                read(stream, "1204f")  # two 301-sample dish rotations
            write(www, name, "data:image/png;base64," + encoded((folder / (name+".png")).read_bytes()))
        if stream.read(1):
            raise ValueError("Unexpected facility data")
    write(www, "facilities", [models, miniature(False), miniature(True)])
    radii.append(2.5)
    extra = {}
    for board in boards:
        key = board.get("art", board["city"].replace(" ", ""))
        if not re.fullmatch("[a-zA-Z]+", key):
            raise ValueError("Invalid city key")
        with (folder / (key+".bin")).open("rb") as stream:
            magic, count = read(stream, "4sI")
            if magic != b"CTY1" or count != len(board["districts"]) or not 1 <= count <= 64:
                raise ValueError(f"Invalid city model for {key}")
            groups = []
            for district in board["districts"]:
                anchor = read(stream, "3f")
                x, z, radius = anchor
                if not 0 < radius < 120 or math.dist([x, z], district["center"]) > .01:
                    raise ValueError(f"Bad anchor for {district['id']}")
                groups.append([radius, parts(stream, anchor, radii)])
            if stream.read(1):
                raise ValueError(f"Unexpected city data for {key}")
            write(www, key, groups)
            extra[board["city"]]=[roof_details(pieces) for _,pieces in groups]
    (www.parent/"RiskConsole-0.5-HD.rchd").write_text(json.dumps(
        {"version":1,"cities":extra},separators=(",",":")),encoding="ascii")


if __name__ == "__main__":
    repo = Path(__file__).resolve().parents[1]
    build(repo, repo / "build/mobile/citytest")
