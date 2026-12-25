#!/usr/bin/env python3
"""Writes the data of the icons that spaces can have.

Downloads the Solar icons and the emoji of Unicode with their search words:
    scripts/icons.py > chromium/chrome/browser/ui/views/tabs/vertical/loft_icon_data.cc
"""
import io
import json
import re
import tarfile
import urllib.request
import xml.etree.ElementTree as ElementTree

SOLAR = 'https://registry.npmjs.org/@iconify-json/solar/-/solar-1.2.18.tgz'
EMOJI = 'https://unicode.org/Public/emoji/16.0/emoji-test.txt'
CLDR = 'https://raw.githubusercontent.com/unicode-org/cldr/release-48/common/'
MAX_WORDS = 10

# The name of each icon, what it's called in Solar, and words to find it by.
ICONS = '''
home home-smile house family flat
work case-round job briefcase office business career
office buildings-2 work company building
city city buildings town urban
shop shop-2 store market business
bank bank money finance government museum
hospital hospital health doctor clinic medicine
suitcase suitcase travel luggage trip
school square-academic-cap university education study graduation student
notebook notebook-bookmark read study book
book book-2 read library novel
guide book-bookmark read manual docs
backpack backpack school hiking bag
calculator calculator math numbers
drafting ruler-pen design draw tools architecture
diploma medal-ribbon-star certificate exam degree
pencil pen-2 write edit draft
presentation presentation-graph slides talk meeting
mail letter email message post
inbox inbox mail tray
mailbox mailbox post letter mail
folder folder files documents
archive archive box storage
document document-text file page writing text
tasks clipboard-list todo checklist list planning
calendar calendar date schedule plan
clock clock-circle time hours
alarm alarm time wake morning
hourglass hourglass time wait
bell bell notification reminder
phone phone-rounded call contact
chat chat-round-dots message talk social
social chat-square-like message heart dating
paperclip paperclip attachment
pin pin important
bookmark bookmark save later reading
tag tag label price sale
key key password access
lock lock private security password
shield shield-check security safe privacy
wallet wallet-2 money finance payment
card card payment credit bank money
money money-bag finance budget salary
coins coins money finance savings
savings piggy-bank money finance pig
bitcoin bitcoin crypto money
chart chart-2 statistics data analytics
pie-chart pie-chart-2 statistics data share
growth graph-up trading stocks statistics finance
law justice-scale legal court justice balance
safe safe-2 vault security money
ticket ticket event cinema
target target goal aim focus
idea lightbulb-bolt light brainstorm inspiration lamp
code code-square programming developer software
terminal programming developer console shell software
server server-2 hosting developer homelab
database database data sql storage
bug bug error developer insect testing
chip cpu-bolt hardware computer electronics
laptop laptop computer device
computer monitor screen desktop device
robot bot ai assistant machine
settings settings gear admin system
wrench wrench tools repair fix
toolbox toolbox tools repair workshop
puzzle puzzle extension game piece
layers layers-minimalistic stack
apps widget grid dashboard
branch git-branch git developer version
figma figma design
colors palette-round design palette swatches
brush paint-brush art painting draw
pen pen-tool vector design illustration
camera camera photo photography
photos gallery image picture pictures
video videocamera-record film movie recording
film clapperboard-play movie cinema video
television tv series watch
music music-note song audio
songs music-notes music audio
headphones headphones-round-sound music audio listen
microphone microphone-3 voice singing recording podcast
record vinyl-record music album audio dj
cassette cassette-2 music tape retro
boombox boombox music radio retro
radio radio music news
podcast podcast audio listen show
soundwave soundwave audio sound voice
gamepad gamepad games gaming controller play
gameboy gameboy games gaming retro play
dice dice games random board
ghost ghost-smile halloween spooky games
ufo ufo alien space
crown crown-star king queen royal premium
trophy cup-star win award prize
medal medal-star award prize win
magic magic-wand-3 wand ai
party confetti celebration event
balloon balloon party birthday
gift gift present birthday christmas
cake cake birthday party food
theatre masks drama acting stage
fair ferris-wheel fun park amusement
rocket rocket-2 launch startup space
satellite satellite space signal
planet planet space saturn astronomy
galaxy black-hole space astronomy
basketball basketball sport ball
football football sport ball soccer
volleyball volleyball sport ball
tennis tennis sport ball
baseball baseball sport ball
table-tennis ping-pong sport
gym dumbbell fitness workout sport
boxing boxing-glove sport fight
bike bicycle cycling sport bicycle
running running-2 sport fitness run jogging
hiking hiking outdoors walking nature
swimming swimming sport pool water
skiing skiing sport winter snow
skateboard skateboard sport skating
golf golf sport flag
bowling bowling sport ball
shoe sport-shoe sneaker running sport
meditation meditation yoga calm health mindfulness
coffee cup-hot cafe drink break
tea tea-cup drink cafe
wine wineglass drink bar
cooking chef-hat chef recipes kitchen food
food fork-knife restaurant dinner lunch eat
burger burger food lunch
pizza pizza food dinner
donut donut-bitten food sweet
cookie cookie food sweet
ice-cream ice-cream-cone food sweet summer
apple apple food fruit health
plane plane travel flight send paper
map map travel places
place map-point location map pin travel
luggage suitcase-tag travel trip holiday
passport passport travel documents
compass compass travel explore direction
globe globus world geography travel
earth earth world planet environment
car car drive vehicle auto
bus bus transport travel
tram tram train transport travel
scooter scooter vehicle delivery moped
ship ship boat cruise sea travel
anchor anchor sea sailing harbor
mountains mountains outdoors nature hiking
campfire bonfire camping outdoors fire
umbrella umbrella rain weather
bed bed sleep hotel
sun sun-2 weather day summer light
moon moon night dark sleep
night moon-stars moon sleep dark
cloud cloud weather storage
snowflake snowflake winter cold christmas
fire fire hot flame trending
bolt bolt energy lightning fast power
drop waterdrop water rain liquid
leaf leaf nature plant green
flower flower nature plant garden spring
sprout sprout plant garden grow
tree tree nature forest garden
cat cat pet animal
dog dog pet animal
rabbit rabbit pet animal bunny
owl owl bird animal night
bird bird animal
fish fish animal sea
butterfly butterfly animal nature
squirrel squirrel animal
turtle turtle animal slow
snail snail animal slow
paw paw pet animal dog cat
star star favorite
bright-star star-shine favorite
shooting-star star-fall wish
stars stars night sky
sparkles sparkles ai magic new
heart heart love favorite
bright-heart heart-shine love
hearts hearts love dating relationship
health heart-pulse medical heart fitness
smile smile-circle happy face
funny emoji-funny-square face joke happy
eye eye watch see vision
glasses glasses reading see
care hand-heart love charity donate
person user account me profile
people users-group-rounded team friends family group
skull skull death danger pirate
sofa sofa-2 living room furniture
lamp lamp light furniture
shirt t-shirt clothes fashion outfit
hanger hanger clothes fashion wardrobe
perfume perfume beauty cosmetics
handbag bag-4 shopping fashion
cart cart-large-2 shopping groceries
shopping bag-smile bag store
web global internet world browser
atom atom science physics
microscope microscope science biology lab
telescope telescope astronomy science space
dna dna science biology genetics
flask flask chemistry science lab experiment
test-tube test-tube chemistry science lab experiment
brain brain mind thinking psychology
pill pill medicine health drug
doctor stethoscope health medicine
fingerprint fingerprint identity security
incognito incognito private spy secret detective
library library collection albums
papers documents files articles reading
feather feather writing light poetry
quote quote text citation
flag flag goal country
infinity infinite forever loop
hashtag hashtag symbol social
like like thumbs up good
verified verified-check done check badge
'''.strip().splitlines()

# For buttons. The picker doesn't show them.
CONTROLS = '''
skip-previous skip-next play pause volume-loud volume-cross to-pip close
'''.split()

HEADER = '''\
// Copyright 2026 The helium-loft Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

// Written by scripts/icons.py. The icons are from Solar by 480 Design, under
// the Creative Commons Attribution 4.0 License, with their coordinates rounded:
// https://creativecommons.org/licenses/by/4.0/
// The names of the emoji are from Unicode, under the Unicode License.

#include "chrome/browser/ui/views/tabs/vertical/loft_icon_data.h"

namespace loft {
'''


def download(url):
    with urllib.request.urlopen(url, timeout=60) as response:
        return response.read()


def parse_path(path):
    """Yields the commands of an SVG path with their numbers."""
    number = re.compile(r'[\s,]*([-+]?(?:\d+\.?\d*|\.\d+)(?:e[-+]?\d+)?)', re.I)
    flag = re.compile(r'[\s,]*([01])')
    counts = dict(m=2, l=2, h=1, v=1, c=6, s=4, q=4, t=2, a=7, z=0)
    position = 0
    while position < len(path):
        if path[position].isalpha():
            command = path[position]
            position += 1
        numbers = []
        for i in range(counts[command.lower()]):
            pattern = flag if command in 'aA' and i in (3, 4) else number
            match = pattern.match(path, position)
            numbers.append(float(match[1]))
            position = match.end()
        yield command, numbers
        command = {'M': 'L', 'm': 'l'}.get(command, command)


def shorten_path(path):
    """Returns the same shape with two decimals.

    Keeps track of where the pen really is, so that errors don't add up."""
    result = ''
    x = y = start_x = start_y = 0
    pen_x = pen_y = 0  # where the rounded path is
    for command, numbers in parse_path(path):
        kind = command.lower()
        if kind == 'z':
            result += 'z'
            x, y = start_x, start_y
            pen_x, pen_y = round(x, 2), round(y, 2)
            continue
        offset_x, offset_y = (x, y) if command.islower() else (0, 0)
        if kind == 'h':
            numbers = [numbers[0] + offset_x, y]
        elif kind == 'v':
            numbers = [x, numbers[0] + offset_y]
        elif kind == 'a':
            numbers[5:] = numbers[5] + offset_x, numbers[6] + offset_y
        else:
            numbers = [n + (offset_y if i % 2 else offset_x)
                       for i, n in enumerate(numbers)]
        x, y = numbers[-2:]
        end = [round(x, 2) - pen_x, round(y, 2) - pen_y]
        if kind == 'm':
            start_x, start_y = x, y
            # Each path starts from the top left, even if it follows another.
            kind, end = ('M', [x, y])
        elif kind == 'h':
            end = end[:1]
        elif kind == 'v':
            end = end[1:]
        elif kind == 'a':
            end = numbers[:5] + end
        else:
            end = [n - (pen_y if i % 2 else pen_x)
                   for i, n in enumerate(numbers[:-2])] + end
        pen_x, pen_y = round(x, 2), round(y, 2)
        words = [f'{n:.2f}'.rstrip('0').rstrip('.') for n in end]
        words = [re.sub(r'^(-?)0\.', r'\1.', word) for word in words]
        words = ['0' if word == '-0' else word for word in words]
        result += kind + ' '.join(words).replace(' -', '-')
    return result


def search_words(name, words):
    """Returns the words that say more than the name does."""
    known = set(re.split(r'[\W_]+', name.lower()))
    result = []
    for word in re.split(r'[^\w’]+', ' '.join(words).lower()):
        if len(word) > 2 and not word.isdigit() and word not in known:
            known.add(word)
            result.append(word)
    return ' '.join(result[:MAX_WORDS])


def shapes(element, is_faint=False):
    """Yields the paths of an SVG element. Those that start with ~ are faint."""
    is_faint = is_faint or element.get('opacity') == '.5'
    path = element.get('d')
    if element.tag in ('circle', 'ellipse'):
        x, y = float(element.get('cx')), float(element.get('cy'))
        rx = float(element.get('rx') or element.get('r'))
        ry = float(element.get('ry') or element.get('r'))
        path = (f'M{x - rx} {y}a{rx} {ry} 0 1 0 {2 * rx} 0'
                f'a{rx} {ry} 0 1 0 {-2 * rx} 0z')
    if path:
        yield '~' * is_faint + shorten_path(path)
    for child in element:
        yield from shapes(child, is_faint)


def icons():
    with tarfile.open(fileobj=io.BytesIO(download(SOLAR))) as archive:
        data = json.load(archive.extractfile('package/icons.json'))
    lines = [(line, 'bold-duotone') for line in ICONS]
    for line, style in lines + [(f'{name} {name}', 'bold') for name in CONTROLS]:
        name, solar_name, *words = line.split()
        solar_name += f'-{style}'
        solar_name = data['aliases'].get(solar_name, {}).get('parent', solar_name)
        body = data['icons'][solar_name]['body']
        paths = shapes(ElementTree.fromstring(f'<svg>{body}</svg>'))
        yield '|'.join([name, ' '.join(words), *paths])


def emoji():
    words = {}
    for file in 'annotations/en.xml', 'annotationsDerived/en.xml':
        for node in ElementTree.fromstring(download(CLDR + file)).iter('annotation'):
            if node.get('type') != 'tts':
                words[node.get('cp').replace('\ufe0f', '')] = node.text.split('|')

    entries = {}
    for line in download(EMOJI).decode().splitlines():
        match = re.match(r'.*; fully-qualified +# (\S+) E[\d.]+ (.+)', line)
        # Leave out what is the same but for the skin, the hair or the gender.
        if match and not re.search(r'[\U0001f3fb-\U0001f3ff\U0001f9b0-\U0001f9b3♀♂➡]',
                                   match[1]) and 'family:' not in match[2]:
            entries[match[2]] = match[1]
    for name, value in entries.items():
        person = re.sub(r'^(wo)?man ', 'person ', name)
        neutral = re.sub(r'^(wo)?man ', '', name)
        if neutral == name or not {person, neutral} & entries.keys() - {name}:
            yield f'{value}|{name}|{search_words(name, words.get(value.replace("\ufe0f", ""), []))}'


def write(name, lines):
    print(f'\nconst char {name}[] =')
    print('\n'.join(f'    {json.dumps(line, ensure_ascii=False)[:-1]}\\n"' for line in lines) + ';')


if __name__ == '__main__':
    print(HEADER, end='')
    write('kIconData', icons())
    write('kEmojiData', emoji())
    print('\n}  // namespace loft')
