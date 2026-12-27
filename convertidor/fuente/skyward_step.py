"""Runs one program of the port's own converters exactly as it is, and tells how far it is.

    python -IB -X utf8 -c "import sys; sys.path.insert(0, FOLDER); import skyward_step; skyward_step.main()" OPTIONS PROGRAM ARGUMENT…

The programs hand their files to a ProcessPoolExecutor. The one they get from here counts what is done, so none of
them has to know about this app. OPTIONS is a JSON object:

    home   the folder that holds the converters
    costs  how much longer than for others a byte takes in the files with an ending, such as {".thp": 0.2}
    memo   functions of theirs whose results are worth keeping, such as "comun.cierra". "films.convert(0>1)": it reads
           the file that its first argument names and writes the one that the second does. "models.L.convert": the
           function of a library, L, that the module has open
    store  where these are kept; without it nothing is
    trace  a folder that gets the names of the converters' files that were used
"""
import ast
import concurrent.futures
import ctypes
import functools
import hashlib
import importlib.util
import inspect
import json
import os
from pathlib import Path
import pickle
import re
import runpy
import shutil
import subprocess
import sys
import threading
import types

OPTIONS = {}
RUN = subprocess.run
EXECUTOR = concurrent.futures.ProcessPoolExecutor


class Progress:
    done = total = growing = 0
    lock = threading.Lock()

    @classmethod
    def add(cls, done=0, total=0, growing=0):
        with cls.lock:
            cls.done += done
            cls.total += total
            cls.growing += growing
            if cls.done and (done or growing) and not cls.growing:
                print(json.dumps(dict(done=cls.done, total=cls.total)), flush=True)


def weight(task):
    """About how much work a task is: the bytes of the file, or of the parts of it, that it names."""
    while isinstance(task, (tuple, list)) and len(task) == 1:
        task = task[0]
    if isinstance(task, (tuple, list)):
        for part in task:
            if isinstance(part, list) and part and all(isinstance(piece, tuple) and len(piece) == 2 for piece in part):
                return sum(size for _, size in part)
        for part in task:
            if isinstance(part, (str, Path)) and os.path.isfile(part):
                return os.path.getsize(part) * OPTIONS.get('costs', {}).get(os.path.splitext(part)[1].lower(), 1)
    return 1


class Pool(EXECUTOR):
    def __init__(self, max_workers=None, mp_context=None, initializer=None, initargs=(), **more):
        prepare()  # what the parent calls itself
        super().__init__(max_workers, mp_context, begin, (OPTIONS, initializer, initargs), **more)

    def map(self, *args, **named):
        """Says nothing until it has handed over every file: on a busy computer the first ones are done before that, and
        they would look like most of the work."""
        Progress.add(growing=1)
        try:
            return super().map(*args, **named)
        finally:
            Progress.add(growing=-1)

    def submit(self, fn, /, *args, **named):
        size = weight(args)
        Progress.add(total=size)
        future = super().submit(fn, *args, **named)
        future.add_done_callback(lambda _: Progress.add(done=size))
        return future


def begin(options, initializer, initargs):
    """In each process of the pool, once the program's modules are there."""
    OPTIONS.update(options)
    subprocess.run = run
    prepare()
    if initializer:
        initializer(*initargs)


def run(command, *args, **named):
    # "cp -c" clones a file on a Mac's disk. Other systems copy it.
    if isinstance(command, list) and command[:2] == ['cp', '-c'] and len(command) == 4 and sys.platform != 'darwin':
        shutil.copyfile(command[2], command[3])
        return subprocess.CompletedProcess(command, 0)
    return RUN(command, *args, **named)


def ours():
    """The converters' modules that are loaded."""
    return [module for module in list(sys.modules.values())
            if isinstance(module, types.ModuleType) and inside(os.path.realpath(getattr(module, '__file__', None) or os.sep), OPTIONS['home'])]


def prepare():
    modules = ours()
    if OPTIONS.get('trace') and not getattr(prepare, 'watching', False):
        prepare.watching = True
        for module in modules:
            note(module.__file__)
        sys.addaudithook(watch)
    if OPTIONS.get('store'):
        for name in OPTIONS.get('memo', ()):
            module, *inside, function = name.partition('(')[0].split('.')
            if module not in sys.modules and not importlib.util.find_spec(module):
                continue
            owner = functools.reduce(lambda thing, part: getattr(thing, part, None), inside, importlib.import_module(module))
            original = getattr(owner, function, None)
            if original is None or hasattr(original, 'kept'):
                continue
            if isinstance(owner, ctypes.CDLL):
                setattr(owner, function, remember_native(name, owner, original))
                continue
            keeping = remember(name, original, *map(int, re.findall(r'\d+', name.partition('(')[2])))
            for other in ours():
                for key, value in list(vars(other).items()):
                    if value is original:
                        setattr(other, key, keeping)


def inside(path, folder):
    return path.startswith(os.path.join(os.path.realpath(folder), ''))


def note(path, seen=set()):
    path = os.path.realpath(path)
    if path.endswith('.pyc'):  # Python looks for it first
        path = importlib.util.source_from_cache(path)
    if path in seen or not inside(path, OPTIONS['home']) or not os.path.isfile(path):
        return
    seen.add(path)
    with open(Path(OPTIONS['trace']) / str(os.getpid()), 'a', encoding='utf-8') as file:
        print(path, file=file)


def watch(event, args):
    """Every file that Python opens for reading, every library that it loads and every program that it starts."""
    try:
        if event == 'open' and isinstance(args[0], (str, bytes, os.PathLike)) and not (args[1] and set(args[1]) & set('wax+')):
            note(os.fsdecode(args[0]))
        elif event == 'ctypes.dlopen' and args[0]:
            note(os.fsdecode(args[0]))
        elif event == 'subprocess.Popen':
            for part in [args[0], *(args[1] if isinstance(args[1], (list, tuple)) else ())]:
                if isinstance(part, (str, bytes, os.PathLike)) and os.path.isfile(part):
                    note(os.fsdecode(part))
    except (OSError, ValueError, TypeError):
        pass


def whole(path, seen):
    """A converter's file, every other one that it imports, wherever it does, and the libraries."""
    path = os.path.realpath(path)
    if path in seen:
        return
    seen.add(path)
    text = Path(path).read_bytes()
    yield text
    for node in ast.walk(ast.parse(text)):
        if isinstance(node, (ast.Import, ast.ImportFrom)):
            base = [node.module or ''] if isinstance(node, ast.ImportFrom) else ['']
            for name in base + ['.'.join(filter(None, (*base, alias.name))) for alias in node.names]:
                for folder in (os.path.dirname(path), OPTIONS['home']):
                    other = os.path.join(folder, *name.split('.')) + '.py'
                    if name and os.path.isfile(other):
                        yield from whole(other, seen)
    for library in OPTIONS.get('libraries', ()):
        yield Path(library).read_bytes()


def fingerprint(thing, seen, state):
    """What a function does: its code, and that of the functions and libraries of its module that it names. Numbers and
    text go to state, to be read at each call. Anything else counts with the whole module, and with those that it imports."""
    thing = inspect.unwrap(thing) if callable(thing) else thing
    if isinstance(thing, types.FunctionType):
        if thing in seen:
            return
        seen.add(thing)
        names = set()
        def code(part):
            yield part.co_code
            for constant in part.co_consts:
                if isinstance(constant, types.CodeType):
                    yield from code(constant)
                else:  # the order of a set is another in each process
                    yield repr(sorted(map(repr, constant)) if isinstance(constant, frozenset) else constant).encode()
            names.update(part.co_names)
            yield repr((part.co_names, part.co_varnames, part.co_flags)).encode()
        yield from code(thing.__code__)
        yield repr((thing.__defaults__, thing.__kwdefaults__)).encode()
        for name in sorted(names):
            if name in thing.__globals__:
                value = thing.__globals__[name]
                yield name.encode()
                if isinstance(value, (int, float, str, bytes)):
                    state.append((thing.__globals__, name))
                elif isinstance(inspect.unwrap(value) if callable(value) else value, (types.FunctionType, ctypes.CDLL)):
                    yield from fingerprint(value, seen, state)
                elif isinstance(value, types.ModuleType) and value not in ours():
                    yield value.__name__.encode()
                else:
                    yield from whole(thing.__globals__['__file__'], seen)
    elif isinstance(thing, ctypes.CDLL):
        yield Path(thing._name).read_bytes()
    else:
        yield repr(thing).encode()


def copy(source, target):
    """A clone where the disk can, which takes no room."""
    if sys.platform == 'darwin' and not RUN(['cp', '-c', source, target], stdin=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode:
        return
    shutil.copyfile(source, target)


def place(version, *given):
    """Where a result is kept. The name is the sum of the function and of all that it was given."""
    key = hashlib.sha256(version.digest())
    for part in given:
        plain = isinstance(part, (bytes, bytearray, memoryview, ctypes.Array))
        part = part if plain else pickle.dumps(part)
        key.update((memoryview(part).nbytes * 2 + plain).to_bytes(8, 'little'))
        key.update(part)
    key = key.hexdigest()
    return Path(OPTIONS['store']) / key[:2] / key


NOT_KEPT = OSError, pickle.UnpicklingError, EOFError


def recall(path):
    result = pickle.loads(path.read_bytes())
    os.utime(path)
    return result


def save(path, result, file=None):
    path.parent.mkdir(parents=True, exist_ok=True)
    new = path.with_name(f'{path.name}.{os.getpid()}')
    if file is not None:
        copy(file, new)
        os.replace(new, f'{path}.file')
    new.write_bytes(pickle.dumps(result, pickle.HIGHEST_PROTOCOL))
    os.replace(new, path)


def remember(name, function, reads=None, writes=None):
    version, state = hashlib.sha256(name.encode()), []
    for part in fingerprint(function, set(), state):
        version.update(len(part).to_bytes(8, 'little') + part)

    @functools.wraps(function)
    def kept(*args, **named):
        given = list(args)
        if reads is not None:  # what the file holds and its name; not where it is, nor where the other one goes
            with open(args[reads], 'rb') as file:
                given[reads] = os.path.basename(args[reads]), hashlib.file_digest(file, 'sha256').digest()
            given[writes] = None
        path = place(version, *given, *sorted(named.items()), [names.get(name) for names, name in state])
        try:
            result = recall(path)
            if writes is not None:
                copy(f'{path}.file', args[writes])
                os.utime(f'{path}.file')
            return result
        except NOT_KEPT:
            pass
        result = function(*args, **named)
        save(path, result, None if writes is None else args[writes])
        return result

    kept.kept = True
    return kept


def remember_native(name, library, function):
    """The same for a function of a library, which may write in the arrays that it is given."""
    version = hashlib.sha256(name.encode() + b'\0' + Path(library._name).read_bytes())

    def kept(*args):
        if not all(isinstance(part, (bytes, int, type(None), ctypes.Array)) for part in args):
            return function(*args)  # what a pointer points at is not known
        path = place(version, *args)
        arrays = [part for part in args if isinstance(part, ctypes.Array)]
        try:
            result, contents = recall(path)
        except NOT_KEPT:
            result = function(*args)
            save(path, (result, [used(array) for array in arrays]))
            return result
        for array, content in zip(arrays, contents):
            ctypes.memset(array, 0, ctypes.sizeof(array))
            ctypes.memmove(array, content, len(content))
        return result

    kept.kept = True
    return kept


def used(array, block=1 << 16):
    """The bytes of an array, without the blocks of zeros at its end."""
    start, end = ctypes.addressof(array), ctypes.sizeof(array)
    while end and ctypes.string_at(start + max(0, end - block), min(end, block)) == bytes(min(end, block)):
        end = max(0, end - block)
    return ctypes.string_at(start, end)


def main():
    OPTIONS.update(json.loads(sys.argv[1]))
    sys.argv = sys.argv[2:]
    concurrent.futures.ProcessPoolExecutor = concurrent.futures.process.ProcessPoolExecutor = Pool
    subprocess.run = run
    if OPTIONS.get('trace'):
        note(sys.argv[0])
        prepare.watching = True
        sys.addaudithook(watch)
    # As if Python had been called with the program itself.
    sys.path.insert(0, str(Path(sys.argv[0]).resolve().parent))
    runpy.run_path(sys.argv[0], run_name='__main__')
