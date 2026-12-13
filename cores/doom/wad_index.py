"""Generate the engine tables and a read-only index for Doom 1.9 shareware."""

import hashlib
from pathlib import Path
import sys
import zlib

sys.path.insert(0, sys.argv[1])
from tools.conv import format as fmt, info, pack, plan, sprites, trig, ui, upstream, wadread
from tools.conv.util import write_if_changed


def array(values):
    return "{" + ",".join(map(str, values)) + "}"


def table(kind, name, rows):
    return f"static const {kind} {name}[] = {{\n" + ",\n".join(map(str, rows)) + "\n};\n"


def pictures(ctx, cfg):
    types = info.roster_types(ctx.wad, ctx.inf, cfg["maps"])
    types, _, weapons = info.closure(ctx.inf, types)
    need = sprites.needed_frames(ctx.inf, ctx.dense, types, weapons)
    ids = {n: i for i, n in enumerate(sorted(sprites.needed_lumps(ctx.frames, need)))}
    menu = ui.select(ctx.wad, cfg["ui_exclude"])
    for _, _, lump in menu:
        ids.setdefault(lump, len(ids))
    return ids, sprites.build_sprdef(ctx.frames, need, ids), ui.uidir(menu, ids)


def graphics(ctx, maps, out):
    cfg = pack.PACKS["E1"]
    wad = ctx.wad
    order, anims, opaque, masked, _, sky = pack.texture_plan(ctx, cfg, maps)
    flats, cycles, _ = pack.flat_plan(ctx, maps, pack.FINALE_DEFAULT)
    ids, frames, menu = pictures(ctx, cfg)
    # Only the small engine directories use the upstream record reader.
    sections = [("SPRDEF", frames, 0), ("UIDIR", menu, len(fmt.UI_NAMES)),
                ("ANIMS", b"".join(anims + cycles), len(anims + cycles)),
                ("STRINGS", pack.strings_section(ctx.up, ctx.deh), 0)]
    index = bytearray()
    entries = []
    for name, data, count in sections:
        entries.append(f"[DMC_SECT_{name}] = {{RG_SNAPSHOT_CAPACITY + {len(index)},"
                       f"{len(data)},{count}}}")
        index.extend(data)
    text = table("uint8_t", "directory", index)
    text += table("img_sect_t", "sections", entries)
    text += table("uint32_t", "patches", (wad.lumps[i][1] for i in ids))
    sprites_range = range(wad.num("S_START") + 1, wad.num("S_END"))
    half = (int(i in sprites_range or wad.name(i) in cfg["ui_half"]) for i in ids)
    text += table("uint8_t", "half_width", half)
    text += table("uint32_t", "flats", (wad.lumps[wad.num(n)][1] for n in flats))
    # Resolve PNAMES references once. Pixel columns stay in their WAD lumps.
    layers, textures = [], []
    for v in order:
        t = ctx.ts.list[v]
        base = int(v in masked)
        levels = int(v in opaque)
        if levels and not base and v != sky:
            levels = min(2, pack.TX.max_levels(t, 0))
        flags = (base << fmt.TF_BASE_SHIFT) | (fmt.TF_MASKED if base else 0)
        if v in masked and ctx.ts.multi_patch_masked_columns(t):
            raise ValueError(f"Composite masked texture {t.name}")
        textures.append(array([len(layers), t.width, t.height, flags, t.log2_sh,
                               t.log2_w, levels, len(t.patches)]))
        for x, y, i in t.patches:
            _, pos, size = wad.lumps[i]
            layers.append(array([pos, size, x, y, ctx.ts.pic(i).width]))
    text += table("Layer", "layers", layers)
    text += table("dmc_texent_t", "textures", textures)
    for name in ("PLAYPAL", "COLORMAP", "DEMO1", pack.FINALE_DEFAULT):
        _, pos, size = wad.lumps[wad.num(name)]
        text += f"#define OFFSET_{name} {pos}u\n#define SIZE_{name} {size}u\n"
    write_if_changed(str(out / "graphics.h"), text)
    return order, flats, order.index(sky)


def levels(ctx, maps, order, flats, sky, out):
    tex = [ctx.ts.list[v].name for v in order]
    switches = {name for pair in ctx.switches for name in pair}
    text = ""
    for key, names in (("textures", tex), ("flats", flats)):
        text += f"static const char {key}[][8] = {{" + ",".join(f'"{n}"' for n in names) + "};\n"
    text += table("uint8_t", "is_switch", (int(n in switches) for n in tex))
    text += table("int16_t", "editor_id", (ctx.inf.mobjinfo[i]["doomednum"] for i in ctx.dense.type_list))
    rows = []
    for m in maps:
        n = int(m.name[3])
        plans, _ = plan.plan_map(ctx.layout, m)
        start = ctx.wad.num(m.name) + 1
        lumps = ctx.wad.lumps[start:start + len(wadread.MAP_LUMPS)]
        fields = [array([pos for _, pos, _ in lumps]), array([size for _, _, size in lumps]),
                  len(m.things), len(m.mutable), len(m.tags), len(m.zclip),
                  pack.par_seconds(ctx.up, ctx.deh, 1, n)]
        for label, values in (("mutable", m.mutable), ("tags", m.tags), ("clip", m.zclip)):
            key = f"{label}_{n}"
            text += table("uint16_t", key, values or [0])
            fields.append(key)
        fields.append(array(array(f".{k}={v}" for k, v in p.items()) for p in plans))
        rows.append(array(fields))
    text += f"#define SKY_ID {sky}\n"
    text += table("Level", "levels", rows)
    write_if_changed(str(out / "levels.h"), text)


def generate(out, path):
    data = path.read_bytes()
    wad = wadread.Wad(data)
    up = upstream.load()
    deh = wadread.dehacked(wad)
    inf, dense = info.build(wad, up, deh)
    ctx = pack.Ctx(wad, data, [], up, deh, inf, dense, plan.load_layout(plan.DEFAULT))
    maps = [ctx.map(name) for name in pack.E1]
    order, flats, sky = graphics(ctx, maps, out)
    levels(ctx, maps, order, flats, sky, out)
    checks = (f"0x{zlib.crc32(data[i:i+4096]):08x}u" for i in range(0, len(data), 4096))
    header = f"#define WAD_SIZE {len(data)}u\n" + table("uint32_t", "page_crc", checks)
    ih, ic, _ = info.emit(inf, dense, hashlib.sha256(data).digest())
    files, _ = trig.emit(trig.build(up, wad.lump("COLORMAP")))
    del files["colormap.c"]
    files["trig_tables.h"] = files["trig_tables.h"].replace("const uint8_t dmc_colormap", "uint8_t dmc_colormap")
    files.update({"dmcdat.h": fmt.emit_header(), "info.h": ih, "info.c": ic, "wad_crc.h": header})
    for name, text in files.items():
        write_if_changed(str(out / name), text)


if __name__ == "__main__":
    generate(Path(sys.argv[2]), Path(sys.argv[3]))
