"""Derive the opaque shadow-test fixture without altering alpha import evidence."""
from pathlib import Path
from PIL import Image
root=Path(__file__).resolve().parent
im=Image.open(root/'albedo.png').convert('RGBA')
im.putalpha(255)
im.save(root/'albedo_opaque.png')
(root/'mirrored_opaque.mtl').write_text((root/'mirrored_normals.mtl').read_text().replace('map_Kd albedo.png','map_Kd albedo_opaque.png'))
(root/'mirrored_opaque.obj').write_text((root/'mirrored_normals.obj').read_text().replace('mtllib mirrored_normals.mtl','mtllib mirrored_opaque.mtl'))
