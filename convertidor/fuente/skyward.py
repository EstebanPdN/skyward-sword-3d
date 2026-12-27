"""The USA disc of Skyward Sword to one data.skyward.

The port's own converters do the work, exactly as they are: engines/skyward holds them and chain.json lists the
steps. This module reads the disc, runs the steps, watches the disk and the memory, reads the result back and only
then gives it its name.
"""
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time

from disc_tools import publish, require

HERE = Path(__file__).resolve().parent
WINDOWS = os.name == 'nt'
NEEDED = 'Use the USA disc of Skyward Sword for Wii (SOUE01, revision 0).'
REGIONS = {'E': 'the USA', 'P': 'Europe', 'J': 'Japan', 'K': 'Korea', 'W': 'Taiwan'}
IMAGES = {b'WBFS', b'RVZ\1', b'WIA\1', b'CISO', b'\1\xc0\x0b\xb1'}
# What the original disc holds, folder by folder: files, bytes and the SHA-256 of their names, sizes and contents.
ORIGINAL = {
    'Font': (1, 49472, '72a0931e867d2559d689fb6dd404d2c1edcad64e32f440bae316e55ad63a3a77'),
    'HomeButton2': (7, 447561, '4e70aac4a729de5a25eaca62fc9b3d83fcb958d0643d8469ba77067cf93f9683'),
    'Layout': (1, 16096, '4c815d45d9dfa3f05458042e63216c032187d7ebd4d8b377849ba3c5d5525d22'),
    'Object': (3, 8887076, '0f559a25bd90c172f12e3a2f94862f8a674f395a4ac61b8857ea83851eb3acba'),
    'SKB': (3, 3882996, '05a7c46c0aa1e0cd01aed9e3a658f2c79fadfe98c4d15519859f3e9ed7a0b88d'),
    'Sound': (294, 1449333248, 'ae39200b67377c5be2e5f2d215778bbbff85c1123717d488603aa505f0eef645'),
    'Stage': (369, 555683009, 'e53293efcaee0fdc8b40dcab0e6c4ac56cee14debc6948d3336eee149d0c813a'),
    'THP': (139, 1877022016, '0fce2206334e4d3fd96ecc3cbe3840364fb842d07e387adfee8ef7c4c2da532b'),
    'US': (75, 24683124, '507595f3bc862daf5cec24a73369ed86fe5637a9e5151bd5f322766cfb9a7f51'),
}
# Beside them there are only these and some empty files. The converters need only rels.arc, for two cloths.
BESIDE = {'sys', 'rels', 'rels.arc', 'opening.bnr', 'RVZELDANP.str'}
PROGRAM = '450a6806f46d59dcf8278db08e06f94865a4b18a'  # SHA-1 of sys/main.dol
FILES = 4.2e9      # bytes of the disc's files, for as long as they are converted
EACH = 750         # MiB that a process of the converters may need


class Stopped(Exception):
    pass


# ---- the disc

def nodtool():
    return Path(os.environ.get('FORGE_NODTOOL') or HERE / ('nodtool.exe' if WINDOWS else 'nodtool'))


def about(image):
    """{id, revision, title, end} of a disc image of any kind that nodtool reads."""
    with image.open('rb') as file:
        head = file.read(0x20)
    plain = head[:4] not in IMAGES
    require(len(head) == 0x20 and (not plain or head[0x18:0x1c] == bytes.fromhex('5d1c9ea3')
                                   or head[0x1c:0x20] == bytes.fromhex('c2339f3d')),
            'This is not the image of a Wii disc. ' + NEEDED)
    found = subprocess.run([nodtool(), '--no-color', 'info', image], stdin=subprocess.DEVNULL, capture_output=True,
                           text=True, encoding='utf-8', errors='replace')
    game = re.search(r'^Game ID: (\S+)', found.stdout, re.M)
    require(found.returncode == 0 and game, 'The disc image cannot be read. Copy the disc again.')
    revision = re.search(r'^Disc \d+, Revision (\d+)', found.stdout, re.M)
    title = re.search(r'^Title: (.*)', found.stdout, re.M)
    data = re.search(r'Type: Data\s.*?Data offset / size: 0x([0-9A-F]+) / 0x([0-9A-F]+)', found.stdout, re.S)
    return dict(id=game[1], revision=int(revision[1]) if revision else 0, title=title[1].strip() if title else '',
                end=sum(int(n, 16) for n in data.groups()) if data and plain else 0)


def right_game(code, revision, title):
    if code != 'SOUE01':
        if code.startswith('SOU') and code[3:4] in REGIONS and code[3] != 'E':
            raise ValueError(f'This is the disc for {REGIONS[code[3]]} ({code}). {NEEDED}')
        raise ValueError(f'This is another game, {title[:60]} ({code}). {NEEDED}'.replace(', (', ' ('))
    require(revision == 0, f'This is revision {revision} of the disc. {NEEDED}')


def folder_files(folder):
    """The folder of the disc's files in a disc that was already extracted, by Dolphin, wit or nodtool."""
    for part in ('', 'files', 'DATA/files', 'data/files', 'DATA'):
        root = folder / part
        if all((root / name).is_dir() for name in ('Stage', 'Object', 'Sound')):
            break
    else:
        raise ValueError('This folder does not hold the files of the disc: Stage, Object, Sound and the others. ' + NEEDED)
    others = sorted(name for name in os.listdir(root) if name not in ORIGINAL and name not in BESIDE and
                    not name.startswith(('.', 'COPYDATE_', 'REV_INFO_', 'URL_INFO_')))
    require(not others, f'This folder holds other things too: {", ".join(others[:4])[:80]}. Leave only the files of the disc in it.')
    for boot in (root / 'sys/boot.bin', root.parent / 'sys/boot.bin'):
        if boot.is_file():
            with boot.open('rb') as file:
                head = file.read(0x60)
            right_game(head[:6].decode('latin-1'), head[7], head[0x20:].split(b'\0')[0].decode('latin-1').strip())
            break
    return root


def files_of(folder):
    """[(path, file, bytes)] of the files under a folder, in order of path. Hidden ones are the computer's."""
    found, waiting = [], ['']
    while waiting:
        inner = waiting.pop()
        with os.scandir(os.path.join(folder, inner)) as entries:
            for entry in entries:
                if entry.name.startswith('.'):
                    continue
                path = inner + entry.name
                if entry.is_dir():
                    waiting.append(path + '/')
                else:
                    found.append((path, entry.path, entry.stat().st_size))
    return sorted(found)


def sums(root, report=lambda share: None):
    """What ORIGINAL says, of the files under root."""
    files = [(name, *file) for name in ORIGINAL if (root / name).is_dir() for file in files_of(root / name)]
    total, done = sum(size for *_, size in files) or 1, 0
    def digest(path):
        with open(path, 'rb') as file:
            return hashlib.file_digest(file, 'sha256').digest()
    result = {name: [0, 0, hashlib.sha256()] for name in ORIGINAL}
    with ThreadPoolExecutor(4) as pool:
        for (name, path, _, size), one in zip(files, pool.map(digest, [path for _, _, path, _ in files])):
            entry = result[name]
            entry[0] += 1
            entry[1] += size
            entry[2].update(f'{name}/{path}\0{size}\0'.encode() + one)
            done += size
            report(done / total)
    return {name: (count, size, digest.hexdigest()) for name, (count, size, digest) in result.items()}


def check_files(root, report=lambda share: None):
    found = sums(root, report)
    wrong = [name for name, right in ORIGINAL.items() if found[name] != right]
    if wrong:
        missing = all(found[name][:2] != ORIGINAL[name][:2] for name in wrong)
        raise ValueError('The disc is ' + ('incomplete' if missing else 'damaged or was changed') + ': its files in ' +
                         ', '.join(wrong[:3]) + (' and others' if len(wrong) > 3 else '') +
                         ' are not those of the original. Copy the disc again.')
    program = root.parent / 'sys/main.dol'
    if program.is_file():
        require(hashlib.sha1(program.read_bytes()).hexdigest() == PROGRAM, 'The game program on this disc was changed. ' + NEEDED)


def run_watched(command, look, log, **options):
    """Runs a program and calls look() while it works."""
    with subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT, **options, **polite()) as child:
        try:
            while child.poll() is None:
                look()
                time.sleep(.2)
        except BaseException:
            child.kill()
            raise
    return child.returncode


def extract(image, folder, log, report):
    total = sum(size for _, size, _ in ORIGINAL.values()) + 160e6
    def look():
        report(min(1, sum(size for *_, size in files_of(folder)) / total) if folder.is_dir() else 0)
    failed = run_watched([nodtool(), '--no-color', 'extract', '-q', '-p', 'data', image, folder], look, log)
    require(not failed and (folder / 'files').is_dir(), 'The disc image cannot be read. Copy the disc again, and check the free space.')
    return folder / 'files'


# ---- the computer

def polite():
    """Other programs go first."""
    if WINDOWS:
        return dict(creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS | subprocess.CREATE_NO_WINDOW)
    return dict(preexec_fn=lambda: os.nice(5))


def processes():
    """How many converters at once: two of every three processors, and those that the free memory allows."""
    sys.path.insert(0, str(HERE / 'zeldatp/Tools/3ds'))
    try:
        import forge_limits
        free = forge_limits.available_memory()
    except ImportError:
        free = None
    finally:
        sys.path.pop(0)
    most = max(1, (os.cpu_count() or 1) * 2 // 3)
    if asked := os.environ.get('FORGE_JOBS'):
        most = max(1, int(asked))
    return max(1, min(most, 4 if free is None else (free - 1024) // EACH))


def room(folder, bytes_):
    free = shutil.disk_usage(folder).free
    require(free >= bytes_, f'The conversion needs {bytes_ / 1e9:.1f} GB of free space and there are {free / 1e9:.1f} GB. Make room on that drive.')


def alone(lock):
    """Holds an open file for as long as this process lives; OSError: another one has it."""
    if WINDOWS:
        import msvcrt
        msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
    else:
        import fcntl
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)


@contextmanager
def workshop(parent):
    """A hidden folder beside the output, and none of those that an interrupted conversion left there."""
    for old in parent.glob('.forge-skyward-*'):
        try:
            with (old / 'lock').open('a') as lock:
                alone(lock)
        except OSError:
            continue
        shutil.rmtree(old, ignore_errors=True)
    with tempfile.TemporaryDirectory(dir=parent, prefix='.forge-skyward-', ignore_cleanup_errors=True) as folder:
        folder = Path(folder)
        with (folder / 'lock').open('a') as lock:
            alone(lock)
            yield folder


# ---- the port's converters

class Chain:
    def __init__(self, home, log, cache, jobs=None, **options):
        """home: the folder that holds the converters. cache: the one they work in, where they keep what they find out.
        options: those of skyward_step.py."""
        self.home, self.log, self.cache, self.jobs = home, log, cache, jobs or processes()
        self.plan = json.loads((home / 'chain.json').read_text(encoding='utf-8'))
        self.options = dict(home=str(home), memo=self.plan.get('memo', []), costs=self.plan.get('costs', {}),
                            libraries=[str(home / native['library']) for native in self.plan['native']], **options)

    def run(self, command, report, look=None, fails=None, **places):
        """One program of the chain. What it says goes to the log."""
        program, *args = [part.format(**places) for part in command]
        env = {**os.environ, 'N': str(self.jobs), **self.plan.get('env', {})}
        start = 'import sys; sys.path.insert(0, sys.argv.pop(1)); import skyward_step; skyward_step.main()'
        said, wrong, share = [], [], 0
        self.log.write(f'{time.strftime("%H:%M:%S")} {program} ({self.jobs} at once)\n')
        with subprocess.Popen([sys.executable, '-IB', '-X', 'utf8', '-c', start, HERE, json.dumps(self.options), self.home / program, *args],
                              stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env, cwd=self.cache,
                              encoding='utf-8', errors='replace', **polite(), **({} if WINDOWS else dict(start_new_session=True))) as child:
            try:
                if look:
                    while child.poll() is None:
                        look()
                        time.sleep(.2)
                for line in child.stdout:
                    if line.startswith('{"done"'):
                        event = json.loads(line)
                        share = max(share, event['done'] / max(1, event['total']))  # the total grows at the start
                        report(share)
                        continue
                    self.log.write(line[:2000].rstrip('\n') + '\n')
                    said = [*said[-3:], line.strip()]
                    if fails and re.search(fails, line):
                        wrong.append(line.strip())
            except BaseException:
                stop(child)
                raise
        if wrong:
            raise RuntimeError('Some files of the game could not be converted: ' + wrong[0][:110])
        if child.returncode:
            if child.returncode in (-9, 137):
                raise RuntimeError('The system stopped the conversion. Close other applications: it may have run out of memory.')
            raise RuntimeError('The conversion stopped: ' + (said[-1] if said else f'exit {child.returncode}')[:150])

    def convert(self, disc, made, report):
        """Every step, from the disc's files to the converted ones."""
        total, before = sum(step['weight'] for step in self.plan['steps']), 0
        for step in self.plan['steps']:
            says, at, width = step['says'], before / total, step['weight'] / total
            report(says, at)
            self.run(step['run'], lambda share: report(says, at + width * share), fails=step.get('fails'), disc=disc, made=made)
            before += step['weight']
        self.as_is(disc, made)

    def as_is(self, disc, made):
        """The files that the game reads as they are on the disc."""
        shutil.rmtree(made / 'as_is', ignore_errors=True)
        for name in self.plan.get('as_is', ()):
            copy = made / 'as_is' / name
            copy.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(disc / name, copy)

    def folders(self, made):
        """What goes into the file, folder by folder. The last one with a path has the say."""
        return [Path(part.format(made=made)) for part in self.plan['pack'] if part.startswith('{made}')]

    def pack(self, made, output, report, *more):
        total = sum(size for folder in self.folders(made) for *_, size in files_of(folder)) or 1
        def look():
            report(min(1, output.stat().st_size / total) if output.exists() else 0)
        self.run([*self.plan['pack'], *more], report, look, made=made, output=output)


def stop(child):
    try:
        if WINDOWS:
            subprocess.run(['taskkill', '/F', '/T', '/PID', str(child.pid)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        else:
            os.killpg(child.pid, 9)
    except OSError:
        child.kill()


def index(file):
    """{path: (offset, bytes)} of a data.skyward. ValueError: it is not a whole one."""
    size = file.seek(0, os.SEEK_END)
    file.seek(0)
    magic, count, length, start = struct.unpack('<4I', file.read(16).ljust(16, b'\0'))
    require(magic == 0x31445753 and 0 < count < 1 << 20 and 0 < length < 1 << 24 and start * 32 <= size, 'data.skyward has no index.')
    entries = list(struct.iter_unpack('<3I', file.read(12 * count)))
    names = file.read(length)
    require(len(entries) == count and len(names) == length and names[-1:] == b'\0', 'data.skyward has a damaged index.')
    found = {names[at:names.index(0, at)].decode(): ((start + place) * 32, bytes_) for at, place, bytes_ in entries}
    require(len(found) == count and list(map(str.encode, found)) == sorted(map(str.encode, found)) and
            all(at + bytes_ <= size for at, bytes_ in found.values()), 'data.skyward has a damaged index.')
    return found


def verify(output, folders, report=lambda share: None):
    """Reads the file back: every converted file is there, and nothing else."""
    wanted = {path.lower(): (file, size) for folder in folders if folder.is_dir() for path, file, size in files_of(folder)}
    with output.open('rb') as data:
        os.fsync(data.fileno()) if not WINDOWS else None
        found = index(data)
        require(found.keys() == wanted.keys(), 'data.skyward does not hold every file.')
        total, done = sum(size for _, size in wanted.values()) or 1, 0
        for name, (at, size) in found.items():
            path, right = wanted[name]
            require(size == right, f'{name} has another size in data.skyward.')
            data.seek(at)
            with open(path, 'rb') as file:
                while size:
                    part = file.read(min(size, 1 << 22))
                    require(part and data.read(len(part)) == part, f'{name} was not written well. Check the drive.')
                    size -= len(part)
                    done += len(part)
            report(done / total)


# ---- the app

def convert(source, output, report):
    """For cartridge.py. report(what is being done, percent)"""
    work = Path(os.environ.get('FORGE_WORK') or tempfile.mkdtemp(prefix='forge-skyward-'))
    work.mkdir(parents=True, exist_ok=True)
    log, previous = work / 'conversion.log', work / 'conversion.previous.log'
    if log.is_file():
        log.replace(previous)
    with log.open('w', encoding='utf-8', errors='replace', buffering=1) as said:
        print(f'Forge {os.environ.get("FORGE_VERSION", "development")} · {sys.platform} · {time.ctime()}', file=said)
        try:
            made_from(source, output, report, said)
        except Exception as error:
            print(f'Conversion stopped: {error}', file=said)
            error.has_log = not isinstance(error, (ValueError, FileExistsError))
            raise
    for file in (log, previous):
        file.unlink(missing_ok=True)
    try:
        work.rmdir()
    except OSError:
        pass  # it holds something else


def made_from(source, output, report, log):
    def phase(says, first, last):
        return lambda share=0: report(says, int(first + (last - first) * share))
    source, output = source.absolute(), output.absolute()  # the converters work in another folder
    report('Checking the disc', 0)
    extracted = source.is_dir()
    if extracted:
        disc = folder_files(source)
    else:
        disc = about(source)
        right_game(disc['id'], disc['revision'], disc['title'])
        require(source.stat().st_size >= disc['end'], 'The disc image is cut short. Copy the disc again.')
    with workshop(output.parent) as folder:
        made, cache, part = folder / 'made', folder / 'cache', folder / (output.name + '.part')
        chain = Chain(HERE / 'skyward', log, cache)
        size = chain.plan['bytes'] * 1.1
        room(folder, 2 * size if extracted else FILES + size)
        made.mkdir()
        cache.mkdir()
        if not extracted:
            disc = extract(source, folder / 'disc', log, phase('Reading the disc', 1, 14))
        check_files(disc, phase('Checking every file of the disc', 14, 17))
        chain.convert(disc, made, lambda says, share: report(says, int(17 + 73 * share)))
        shutil.rmtree(folder / 'disc', ignore_errors=True)  # makes room for the file
        chain.pack(made, part, phase('Writing ' + output.name, 90, 95))
        verify(part, chain.folders(made), phase('Reading it back', 95, 99))
        publish(part, output)
