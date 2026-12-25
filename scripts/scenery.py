#!/usr/bin/env python3
"""Makes the landscapes for new tabs from paintings in the public domain.

Fetches scans that museums have released under CC0, separates the land from the
sky, and reduces both to what the browser needs: a small picture of the land,
and the few colors it's made of. The browser adds a sky and the light, in the
colors of the theme.

Needs numpy, scipy and Pillow:
    scripts/scenery.py [--scans DIRECTORY]
"""
import argparse
import dataclasses
import io
import pathlib
import urllib.request

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageOps
from scipy import ndimage
from scipy.cluster.vq import kmeans2
from scipy.spatial import cKDTree

ROOT = pathlib.Path(__file__).resolve().parent.parent
DATA = ROOT / 'chromium/chrome/browser/resources/loft/scenery.bin'
TABLE = ROOT / 'chromium/chrome/browser/ui/views/tabs/vertical/loft_scenery_data.cc'

# How wide the pictures are, and how much there is of them below the horizon.
WIDTH = 800
DEPTH = 350
COLORS = 24
# The work is done at a multiple of that size.
DETAIL = 3


@dataclasses.dataclass
class Scene:
    name: str
    title: str
    artist: str
    year: str
    museum: str
    scan: str
    # The colors of themes that it suits best.
    suits: tuple
    # How far down the sky the star is. It's always in the middle, so nothing
    # else should be there.
    star: float
    # Down to `above`, there's only sky, and from `below`, only land. All
    # positions are fractions of the painting.
    above: float
    below: float
    horizon: float
    trim: float = 0.012
    zoom: float = 1.0
    x: float = 0.5
    is_mirrored: bool = False
    # Areas that are covered with what is to the left of them, mirrored.
    covered: tuple = ()
    # Whether the ground ends with water, which can reflect the rest.
    has_water: bool = False
    # Areas that show more of the sky's colors: left, top, right, bottom.
    sky: tuple = ()
    # Areas that never have any land.
    clear: tuple = ()
    # Lines from the left to the right that have only land below them,
    # respectively only sky above.
    ridges: tuple = ()
    skylines: tuple = ()
    # Areas where everything brighter is a cloud, or everything darker a tree:
    # the same as above, and the lightness.
    clouds: tuple = ()
    trees: tuple = ()
    # How far the colors go along with a light theme.
    tint: float = 0.28


SCENES = [
    Scene('Pond', 'The Little Pond, Appledore', 'Childe Hassam', '1890',
          'The Art Institute of Chicago', 'artic:105462',
          (0xC9DDE9, 0x6FA8B8), 0.81, 0.44, 0.60, 0.53),
    Scene('Path', 'The Old Road to the Sea', 'William Merritt Chase', 'about 1893',
          'The Cleveland Museum of Art', 'cleveland:117715',
          (0xE3AC38, 0xF0E0CD), 0.77, 0.36, 0.60, 0.50,
          ridges=(((0, 0.49), (0.1, 0.486), (0.25, 0.489), (0.35, 0.499), (0.75, 0.501),
                   (1, 0.504)),)),
    Scene('Poppies', 'Poppy Field (Giverny)', 'Claude Monet', '1890–91',
          'The Art Institute of Chicago', 'artic:4783',
          (0xD37B8B, 0xF4D3D0), 0.42, 0.06, 0.70, 0.655, zoom=0.86, x=0.0,
          sky=((0.22, 0.30, 0.36, 0.40), (0.72, 0.30, 0.90, 0.50)),
          clear=((0.0, 0.0, 0.32, 0.375), (0.28, 0.0, 0.39, 0.51), (0.72, 0.0, 0.89, 0.50)),
          clouds=((0.0, 0.0, 1.0, 0.56, 0.645),),
          trees=((0.0, 0.0, 1.0, 0.64, 0.61),),
          ridges=(((0, 0.635), (1, 0.635)),
                  ((0, 0.62), (0.06, 0.56), (0.09, 0.48), (0.13, 0.45), (0.17, 0.50),
                   (0.23, 0.57), (0.25, 0.64)),
                  ((0.42, 0.62), (0.44, 0.56), (0.46, 0.54), (0.48, 0.57), (0.5, 0.62)),
                  ((0.6, 0.65), (0.65, 0.62), (0.72, 0.585), (0.76, 0.56), (0.85, 0.545),
                   (0.94, 0.535), (1, 0.53)),
                  ((0.96, 0.52), (0.962, 0.40), (0.97, 0.33), (0.98, 0.33), (1, 0.40)))),
    Scene('River', 'Banks of the Seine, Vétheuil', 'Claude Monet', '1880',
          'National Gallery of Art, Washington', 'nga:46652',
          (0x3EB489, 0xD3E2C8), 0.66, 0.05, 0.44, 0.335,
          clouds=((0.0, 0.0, 1.0, 0.291, 0.60), (0.7, 0.2, 1.0, 0.295, 0.55)),
          ridges=(((0, 0.30), (0.3, 0.3), (0.8, 0.31), (0.85, 0.3), (1, 0.30)),)),
    Scene('Cliff', 'Low Tide at Pourville, near Dieppe', 'Claude Monet', '1882',
          'The Cleveland Museum of Art', 'cleveland:125234',
          (0x4691C3, 0x2F5F8A), 0.4, 0.30, 0.64, 0.575,
          clear=((0.0, 0.0, 1.0, 0.366),),
          ridges=(((0, 0.556), (0.2, 0.55), (0.27, 0.544), (0.305, 0.541), (0.336, 0.538),
                   (0.36, 0.543), (0.39, 0.54), (0.439, 0.538), (0.467, 0.54), (0.47, 0.497),
                   (0.475, 0.474), (0.482, 0.454), (0.496, 0.446), (0.504, 0.436), (0.511, 0.408),
                   (0.518, 0.401), (0.536, 0.383), (0.552, 0.377), (0.583, 0.374), (0.649, 0.374),
                   (0.75, 0.385), (0.9, 0.4), (1, 0.405)),),
          skylines=(((0, 0.552), (0.2, 0.547), (0.27, 0.541), (0.305, 0.537), (0.336, 0.534),
                     (0.36, 0.539), (0.39, 0.536), (0.439, 0.534), (0.466, 0.536), (0.467, 0.495),
                     (0.472, 0.47), (0.478, 0.449), (0.492, 0.444), (0.501, 0.43), (0.507, 0.404),
                     (0.514, 0.396), (0.533, 0.378), (0.55, 0.37), (0.583, 0.366), (0.75, 0.367),
                     (0.78, 0.369), (0.805, 0.374), (0.832, 0.378), (0.859, 0.384), (0.886, 0.391),
                     (0.941, 0.392), (0.968, 0.391), (1, 0.393)),)),
    Scene('Marsh', 'Sunlight and Shadow: The Newbury Marshes', 'Martin Johnson Heade',
          'about 1871–75', 'National Gallery of Art, Washington', 'nga:126145',
          (0x7B7B6D, 0x8A9A5B), 0.55, 0.05, 0.80, 0.70, zoom=0.555, x=0.04,
          covered=((0.548, 0.885, 0.6, 0.985),),
          sky=((0.55, 0.35, 1.0, 0.60),), has_water=True, tint=0.45),
    Scene('Mountain', 'A Home in the Wilderness', 'Sanford Robinson Gifford', '1866',
          'The Cleveland Museum of Art', 'cleveland:144968',
          (0x4F7283, 0x7873AF), 0.4, 0.12, 0.66, 0.55, zoom=0.86, x=1.0,
          is_mirrored=True, sky=((0.0, 0.2, 0.12, 0.36), (0.62, 0.2, 1.0, 0.38)),
          ridges=(((0, 0.447), (0.039, 0.445), (0.082, 0.455), (0.115, 0.445), (0.151, 0.422),
                   (0.214, 0.407), (0.227, 0.421), (0.263, 0.426), (0.299, 0.434), (0.316, 0.415),
                   (0.332, 0.395), (0.342, 0.361), (0.352, 0.336), (0.368, 0.331), (0.408, 0.336),
                   (0.454, 0.358), (0.5, 0.379), (0.592, 0.381), (0.664, 0.391), (0.697, 0.391),
                   (0.727, 0.399), (0.776, 0.437), (0.822, 0.467), (0.849, 0.437), (0.875, 0.422),
                   (0.921, 0.407), (0.961, 0.4), (1, 0.412)),),
          skylines=(((0, 0.441), (0.039, 0.439), (0.082, 0.449), (0.115, 0.439), (0.151, 0.416),
                     (0.214, 0.401), (0.227, 0.415), (0.263, 0.42), (0.299, 0.428), (0.316, 0.409),
                     (0.332, 0.389), (0.342, 0.356), (0.352, 0.33), (0.368, 0.325), (0.408, 0.33),
                     (0.454, 0.353), (0.5, 0.374), (0.592, 0.376), (0.664, 0.385), (0.697, 0.385),
                     (0.727, 0.393), (0.776, 0.431), (0.822, 0.461), (0.849, 0.431),
                     (0.875, 0.416), (0.921, 0.401), (0.961, 0.394), (1, 0.406)),),
          tint=0.8),
    Scene('Stacks', 'Stacks of Wheat (End of Summer)', 'Claude Monet', '1890–91',
          'The Art Institute of Chicago', 'artic:64818',
          (0x6B4A86, 0xC07A98), 0.59, 0.12, 0.62, 0.40,
          sky=((0.0, 0.12, 1.0, 0.2),),
          ridges=(((0, 0.328), (0.039, 0.331), (0.066, 0.333), (0.118, 0.316), (0.141, 0.326),
                   (0.164, 0.316), (0.197, 0.305), (0.23, 0.291), (0.276, 0.298), (0.329, 0.298),
                   (0.355, 0.292), (0.395, 0.303), (0.461, 0.294), (0.526, 0.298), (0.592, 0.3),
                   (0.632, 0.305), (0.658, 0.316), (0.684, 0.344), (0.692, 0.351), (0.724, 0.339),
                   (0.74, 0.305), (0.766, 0.291), (0.796, 0.3), (0.816, 0.328), (0.832, 0.35),
                   (0.855, 0.35), (0.908, 0.335), (0.954, 0.339), (1, 0.353)),),
          skylines=(((0, 0.32), (0.039, 0.324), (0.066, 0.326), (0.118, 0.309), (0.141, 0.319),
                     (0.164, 0.309), (0.197, 0.298), (0.23, 0.283), (0.276, 0.29), (0.329, 0.29),
                     (0.355, 0.285), (0.395, 0.296), (0.461, 0.287), (0.526, 0.29), (0.592, 0.292),
                     (0.632, 0.298), (0.658, 0.309), (0.684, 0.337), (0.692, 0.344), (0.724, 0.331),
                     (0.74, 0.298), (0.766, 0.283), (0.796, 0.292), (0.816, 0.32), (0.832, 0.342),
                     (0.855, 0.342), (0.908, 0.328), (0.954, 0.331), (1, 0.346)),)),
    Scene('Cypress', 'Wheat Field with Cypresses', 'Vincent van Gogh', '1889',
          'The Metropolitan Museum of Art', 'met:DP-42549-001',
          (0x996E48, 0x4E7A5A), 0.56, 0.10, 0.78, 0.62, trim=0.035,
          clear=((0.0, 0.0, 0.095, 0.665), (0.0, 0.0, 0.33, 0.52), (0.33, 0.0, 0.70, 0.482)),
          clouds=((0.0, 0.0, 1.0, 0.50, 0.50), (0.0, 0.50, 0.30, 0.66, 0.52),
                  (0.30, 0.48, 0.56, 0.565, 0.50)),
          trees=((0.70, 0.02, 0.93, 0.60, 0.40),),
          ridges=(((0, 0.69), (0.05, 0.675), (0.1, 0.68)),
                  ((0.1, 0.70), (0.12, 0.655), (0.16, 0.615), (0.2, 0.585), (0.27, 0.58),
                   (0.33, 0.61), (0.36, 0.62)),
                  ((0.32, 0.6), (0.36, 0.565), (0.41, 0.55), (0.45, 0.555), (0.48, 0.525),
                   (0.52, 0.51), (0.57, 0.505), (0.61, 0.49), (0.65, 0.495), (0.69, 0.515),
                   (0.73, 0.49), (0.77, 0.485), (0.8, 0.5)),
                  ((0.74, 0.62), (0.76, 0.58), (0.9, 0.58), (0.94, 0.6)),
                  ((0.91, 0.52), (0.94, 0.48), (0.97, 0.47), (1, 0.475)))),
    Scene('Garden', 'Cypress and Poppies', 'Elihu Vedder', '1880–90',
          'The Metropolitan Museum of Art', 'met:DT7413',
          (0xC1575C, 0x8F3A2F), 0.45, 0.05, 0.62, 0.52, trim=0.02, zoom=0.66,
          x=0.44, clouds=((0.0, 0.0, 1.0, 0.445, 0.40),),
          trees=((0.0, 0.0, 1.0, 0.5, 0.34),),
          ridges=(((0.345, 0.434), (0.43, 0.434), (0.625, 0.44), (0.74, 0.443), (0.86, 0.447),
                   (1, 0.45)),), tint=0.5),
    Scene('Meadow', 'Meadow', 'Alfred Sisley', '1875',
          'National Gallery of Art, Washington', 'nga:52227',
          (0xA9C2A0, 0x3B4533), 0.73, 0.20, 0.62, 0.52,
          sky=((0.0, 0.35, 0.55, 0.50), (0.55, 0.3, 0.72, 0.48)),
          skylines=(((0, 0.547), (0.02, 0.549), (0.025, 0.56), (0.06, 0.56), (0.075, 0.549),
                     (0.09, 0.545), (0.113, 0.549), (0.131, 0.557), (0.15, 0.564), (0.206, 0.565),
                     (0.237, 0.564), (0.282, 0.56), (0.369, 0.558), (0.46, 0.552), (0.5, 0.549),
                     (0.506, 0.539), (0.53, 0.539), (0.537, 0.549), (0.55, 0.544), (0.569, 0.542),
                     (0.585, 0.549), (0.657, 0.55), (0.66, 0.54), (0.681, 0.538), (0.698, 0.54),
                     (0.703, 0.552), (0.719, 0.56)),),
          ridges=(((0, 0.56), (0.15, 0.57), (0.28, 0.565), (0.46, 0.557), (0.5, 0.553),
                   (0.6, 0.553), (0.72, 0.565)),)),
    Scene('Rocks', 'A North East Headland', 'Childe Hassam', '1901',
          'National Gallery of Art, Washington', 'nga:166452',
          (0xD87249, 0xE2C9B0), 0.73, 0.06, 0.40, 0.175,
          ridges=(((0, 0.162), (1, 0.164)),)),
    Scene('Hill', 'Green Wheat Fields, Auvers', 'Vincent van Gogh', '1890',
          'National Gallery of Art, Washington', 'nga:163323',
          (0x4DDCC8, 0x8CCB8F), 0.66, 0.12, 0.62, 0.45,
          sky=((0.0, 0.2, 0.9, 0.38),), clear=((0.66, 0.0, 1.0, 0.452),),
          clouds=((0.0, 0.0, 1.0, 0.5, 0.88),),
          ridges=(((0, 0.445), (0.1, 0.45), (0.2, 0.465), (0.28, 0.43), (0.35, 0.41),
                   (0.42, 0.42), (0.6, 0.425), (0.7, 0.465), (0.85, 0.475), (1, 0.5)),),
          skylines=(((0.454, 0.417), (0.487, 0.428), (0.495, 0.413), (0.505, 0.407),
                     (0.511, 0.427), (0.526, 0.431), (0.566, 0.425)),
                    ((0.648, 0.4), (0.659, 0.418), (0.668, 0.433), (0.681, 0.449),
                     (0.724, 0.465)))),
    Scene('Flock', 'Haystacks: Autumn', 'Jean-François Millet', 'about 1874',
          'The Metropolitan Museum of Art', 'met:DP124093',
          (0xEDA56A, 0x4D361A), 0.37, 0.05, 0.62, 0.50, trim=0.02,
          sky=((0.0, 0.2, 0.2, 0.42),),
          clear=((0.0, 0.0, 0.20, 0.40), (0.80, 0.0, 1.0, 0.40)),
          ridges=(((0, 0.503), (0.207, 0.5)),
                  ((0.763, 0.466), (0.799, 0.469), (0.82, 0.461), (0.85, 0.46), (0.857, 0.455),
                   (0.918, 0.443), (0.928, 0.445), (0.934, 0.46), (0.98, 0.459), (0.997, 0.486),
                   (1, 0.498)))),
    Scene('Tundra', 'Northern Landscape, Spring', 'Caspar David Friedrich', 'about 1825',
          'National Gallery of Art, Washington', 'nga:130555',
          (0x8E8E93, 0x6C697F), 0.62, 0.30, 0.62, 0.56,
          ridges=(((0, 0.536), (0.02, 0.538), (0.03, 0.552), (0.066, 0.541), (0.105, 0.543),
                   (0.164, 0.556), (0.178, 0.543), (0.197, 0.517), (0.211, 0.509), (0.234, 0.509),
                   (0.243, 0.492), (0.283, 0.463), (0.316, 0.474), (0.342, 0.483), (0.368, 0.492),
                   (0.408, 0.506), (0.434, 0.512), (0.461, 0.515), (0.507, 0.522), (0.546, 0.517),
                   (0.579, 0.521), (0.605, 0.514), (0.638, 0.518), (0.678, 0.533), (0.717, 0.552),
                   (0.77, 0.563), (0.809, 0.552), (0.855, 0.533), (0.878, 0.533), (0.908, 0.552),
                   (0.947, 0.584), (0.967, 0.593), (1, 0.596)),),
          skylines=(((0, 0.532), (0.02, 0.534), (0.03, 0.547), (0.066, 0.536), (0.105, 0.538),
                     (0.164, 0.552), (0.178, 0.538), (0.197, 0.513), (0.211, 0.504), (0.234, 0.504),
                     (0.243, 0.488), (0.283, 0.459), (0.316, 0.47), (0.342, 0.479), (0.368, 0.488),
                     (0.408, 0.502), (0.434, 0.508), (0.461, 0.511), (0.507, 0.518), (0.546, 0.513),
                     (0.579, 0.516), (0.605, 0.51), (0.638, 0.514), (0.678, 0.529), (0.717, 0.547),
                     (0.77, 0.558), (0.809, 0.547), (0.855, 0.529), (0.878, 0.528), (0.908, 0.547),
                     (0.947, 0.579), (0.967, 0.589), (1, 0.591)),), tint=0.6),
    Scene('Bay', 'Beacon Rock, Newport Harbor', 'John Frederick Kensett', '1857',
          'National Gallery of Art, Washington', 'nga:42389',
          (0x0C292F, 0x9EA9AC), 0.66, 0.20, 0.75, 0.64, zoom=0.86, x=0.0,
          has_water=True, tint=0.55),
]


def fetch(scan, scans):
    path = scans / f'{scan.replace(":", "-")}.jpg'
    if not path.exists():
        museum, key = scan.split(':')

        def get(url):
            request = urllib.request.Request(
                url, headers={'User-Agent': 'Mozilla/5.0 (X11; Linux x86_64) helium-loft'})
            with urllib.request.urlopen(request, timeout=120) as response:
                return response.read()

        def look_up(url, *keys):
            import json
            value = json.loads(get(url))
            for k in keys:
                value = value[k]
            return value

        if museum == 'artic':
            image = look_up(f'https://api.artic.edu/api/v1/artworks/{key}?fields=image_id',
                            'data', 'image_id')
            url = f'https://www.artic.edu/iiif/2/{image}/full/3000,/0/default.jpg'
        elif museum == 'cleveland':
            url = look_up(f'https://openaccess-api.clevelandart.org/api/artworks/{key}',
                          'data', 'images', 'print', 'url')
        elif museum == 'met':
            wing = 'ad' if key == 'DT7413' else 'ep'
            url = f'https://images.metmuseum.org/CRDImages/{wing}/original/{key}.jpg'
        else:
            url = f'https://api.nga.gov/iiif/{NGA_IMAGES[key]}/full/3000,/0/default.jpg'
        path.write_bytes(get(url))
    return Image.open(path).convert('RGB')


# The National Gallery of Art names its images differently than its paintings.
NGA_IMAGES = {
    '46652': '5dd2009f-7782-43d8-9892-be5733d8f43b',
    '126145': '0a11bd7a-9993-4e27-939d-dc264bb2cba4',
    '52227': '1c2440bb-63a8-434b-8cd9-8307226aa917',
    '166452': '0dff6c29-1e00-45cb-90ba-49a8ef600e15',
    '163323': 'b479275a-4f8a-4702-83c2-9dcc4cbe60ce',
    '130555': '40bb6453-0326-4377-8ffd-872226a0e5d8',
    '42389': 'c31769b8-f5f8-41bd-b204-1e838690c219',
}

LMS = np.array([[0.4122214708, 0.5363325363, 0.0514459929],
                [0.2119034982, 0.6806995451, 0.1073969566],
                [0.0883024619, 0.2817188376, 0.6299787005]])
LAB = np.array([[0.2104542553, 0.7936177850, -0.0040720468],
                [1.9779984951, -2.4285922050, 0.4505937099],
                [0.0259040371, 0.7827717662, -0.8086757660]])


def to_oklab(rgb):
    linear = np.where(rgb <= 0.04045, rgb / 12.92, ((rgb + 0.055) / 1.055) ** 2.4)
    return np.cbrt(linear @ LMS.T) @ LAB.T


def from_oklab(lab):
    linear = np.clip((lab @ np.linalg.inv(LAB).T) ** 3 @ np.linalg.inv(LMS).T, 0, 1)
    return np.where(linear <= 0.0031308, linear * 12.92, 1.055 * linear ** (1 / 2.4) - 0.055)


def cluster(points, count, random):
    """Returns the `count` most typical points."""
    points = points[random.permutation(len(points))[:16000]]
    return kmeans2(points, count, minit='++', iter=30, rng=random)[0]


def find_land(scene, rgb):
    """Returns where the land is, by learning the colors of it and of the sky."""
    random = np.random.default_rng(4)
    height, width = rgb.shape[:2]
    lab = to_oklab(rgb)
    # Differences in color count for more than those in lightness.
    points = ndimage.gaussian_filter(lab, (1, 1, 0)) * [1, 2.2, 2.2]
    top, bottom = int(scene.above * height), int(scene.below * height)

    def area(box):
        return (slice(int(box[1] * height), int(box[3] * height)),
                slice(int(box[0] * width), int(box[2] * width)))

    skies = [points[:max(top, 4)]] + [points[area(box)] for box in scene.sky]

    def distance_to(areas, count):
        samples = [a.reshape(-1, 3) for a in areas]
        samples = [s[random.permutation(len(s))[:9000]] for s in samples]
        tree = cKDTree(cluster(np.concatenate(samples), count, random))
        return tree.query(points.reshape(-1, 3))[0].reshape(height, width)

    to_sky = distance_to(skies, 10 + 4 * len(scene.sky))
    to_land = distance_to([points[bottom:]], 40)
    row = np.arange(height)[:, None] / height
    height_bonus = np.clip((row - scene.above) / (scene.below - scene.above), 0, 1) - 0.5
    score = (to_sky - to_land) / (to_sky + to_land + 0.015) + 0.7 * height_bonus
    land = ndimage.gaussian_filter(score, 0.8) > 0
    land[:top] = False
    land[bottom:] = True

    lightness = ndimage.gaussian_filter(lab[..., 0], 1)
    for box in scene.clear:
        land[area(box)] = False
    for *box, limit in scene.clouds:
        land[area(box)] &= lightness[area(box)] < limit
    for *box, limit in scene.trees:
        land[area(box)] |= lightness[area(box)] < limit

    def beside(lines, end):
        """Returns what is between the lines and the row `end`."""
        areas = Image.new('1', (width, height))
        for line in lines:
            outline = [*line, (line[-1][0], end), (line[0][0], end)]
            ImageDraw.Draw(areas).polygon([(x * width, y * height) for x, y in outline], fill=1)
        return np.asarray(areas)

    land |= beside(scene.ridges, scene.below)
    land &= ~beside(scene.skylines, 0)

    # Everything is connected to the ground, and holes have to be big enough to
    # look like sky between branches.
    parts, _ = ndimage.label(land, np.ones((3, 3)))
    ground = np.unique(parts[bottom])
    land = np.isin(parts, ground[ground > 0])
    holes, count = ndimage.label(~land)
    sizes = ndimage.sum(~land, holes, range(1, count + 1))
    middles = np.array(ndimage.center_of_mass(~land, holes, range(1, count + 1)))[:, 0]
    is_filled = (sizes < 24) | (middles > bottom * 0.985)
    return land | np.isin(holes, 1 + np.where(is_filled)[0])


def build(scene, scan):
    """Returns the picture, where only the land is opaque, and the horizon's row."""
    width, height = scan.size
    for box in scene.covered:
        left, top, right, bottom = (int(v * size) for v, size in
                                    zip(box, (width, height, width, height)))
        cover = ImageOps.mirror(scan.crop((2 * left - right, top, left, bottom)))
        edge = height // 100
        mask = Image.new('L', cover.size)
        mask.paste(255, (0, edge, cover.width, cover.height - edge))
        scan.paste(cover, (left, top), mask.filter(ImageFilter.GaussianBlur(edge / 2)))
    trim = scene.trim
    scan = scan.crop((int(width * trim), int(height * trim), int(width * (1 - trim)),
                      int(height * (1 - trim))))
    if scene.is_mirrored:
        scan = ImageOps.mirror(scan)
    width, height = scan.size
    part = int(width * scene.zoom)
    left = int((width - part) * scene.x)
    scale = WIDTH * DETAIL / part
    scan = scan.resize((WIDTH * DETAIL, int(height * scale)), Image.LANCZOS,
                       box=(left, 0, left + part, height))
    rgb = np.asarray(scan, np.float32) / 255
    land = find_land(scene, rgb)

    horizon = int(scene.horizon * rgb.shape[0])
    missing = horizon + DEPTH * DETAIL - rgb.shape[0]
    if missing > 0:
        # There isn't enough of the ground, so it goes on with a part of itself
        # that is turned around, which nobody notices when they blend.
        blend = 0 if scene.has_water else 40 * DETAIL
        more = rgb[-missing - blend:][::-1, :: 1 if scene.has_water else -1]
        share = np.linspace(0, 1, blend)[:, None, None]
        seam = rgb[len(rgb) - blend:] * (1 - share) + more[:blend] * share
        rgb = np.concatenate([rgb[:len(rgb) - blend], seam, more[blend:]])
        land = np.concatenate([land, np.ones((missing, land.shape[1]), bool)])
    rgb, land = (part[:horizon + DEPTH * DETAIL] for part in (rgb, land))

    # The colors of the land go on behind the sky, so that none of the painted
    # sky is left along its edge.
    core = ndimage.binary_erosion(land, iterations=2) | (land & (
        np.arange(len(land))[:, None] > horizon))
    distance, nearest = ndimage.distance_transform_edt(~core, return_indices=True)
    near = distance < 10 * DETAIL
    filled = rgb[tuple(nearest)]
    rgb = np.where(core[..., None], rgb, np.where(near[..., None], filled, rgb[land].mean(0)))

    rows = len(rgb) // DETAIL
    start = len(rgb) - rows * DETAIL
    rgb, land = rgb[start:], land[start:]
    horizon = (horizon - start) // DETAIL
    cells = (rows, DETAIL, WIDTH, DETAIL)
    small = rgb.reshape(*cells, 3).mean((1, 3))
    opaque = land.reshape(cells).mean((1, 3)) > 0.5
    first = max(int(np.argmax(opaque.any(1))) - 2, 0)
    small, opaque = small[first:], opaque[first:]
    pixels = np.dstack([small, opaque]).clip(0, 1)
    return (pixels * 255 + 0.5).astype(np.uint8), horizon - first


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--scans', type=pathlib.Path,
                        default=pathlib.Path.home() / '.cache/helium-loft/scans')
    arguments = parser.parse_args()
    arguments.scans.mkdir(parents=True, exist_ok=True)

    data, rows = b'', []
    for scene in SCENES:
        pixels, horizon = build(scene, fetch(scene.scan, arguments.scans))
        picture, outline = io.BytesIO(), io.BytesIO()
        Image.fromarray(pixels[..., :3]).save(picture, 'JPEG', quality=80, optimize=True)
        Image.fromarray(pixels[..., 3]).convert('1').save(outline, 'PNG', optimize=True)
        lab = to_oklab(pixels[pixels[..., 3] > 0][:, :3] / 255)
        colors = cluster(lab * [1, 2.2, 2.2], COLORS, np.random.default_rng(2)) / [1, 2.2, 2.2]
        colors = colors[np.argsort(colors[:, 0])]
        colors = (from_oklab(colors) * 255 + 0.5).astype(int) @ [65536, 256, 1]
        hexes = [f'0x{color:06X}' for color in colors]
        lines = ',\n      '.join(', '.join(hexes[i:i + 6]) for i in range(0, COLORS, 6))
        rows.append(f'''    {{u"{scene.name}",
     u"{scene.title}",
     u"{scene.artist}, {scene.year}",
     {{0x{scene.suits[0]:06X}, 0x{scene.suits[1]:06X}}},
     {scene.star}f,
     {scene.tint}f,
     {horizon},
     {len(data)},
     {picture.tell()},
     {outline.tell()},
     {{{lines}}}}},
''')
        print(f'{scene.name:9} {pixels.shape[1]}x{pixels.shape[0]}, '
              f'{picture.tell() // 1024} + {outline.tell() // 1024} KB')
        data += picture.getvalue() + outline.getvalue()

    DATA.parent.mkdir(parents=True, exist_ok=True)
    DATA.write_bytes(data)
    TABLE.write_text(f'''// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

// Generated by scripts/scenery.py. The paintings are in the public domain, and
// the museums have released their scans under CC0.

#include "chrome/browser/ui/views/tabs/vertical/loft_scenery_data.h"

#include "base/containers/to_array.h"

namespace loft {{

namespace {{

constexpr auto kScenes = std::to_array<Scene>({{
{''.join(rows)}}});

}}  // namespace

base::span<const Scene> GetScenes() {{
  return kScenes;
}}

}}  // namespace loft
''', encoding='utf-8')
    print(f'{len(data) // 1024} KB in total')


if __name__ == '__main__':
    main()
