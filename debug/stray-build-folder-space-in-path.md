# Stray build folder `~/Documents/Project/E-Ink` (space in path)

## Symptoms
- An unexpected folder `~/Documents/Project/E-Ink` appeared next to `E-Ink Card/`.
- It held only CMake/ninja build files (`CMakeCache.txt`, `build.ninja`, `compile_commands.json`, `log/`),
  no source code and no `.bin`/`.elf`.
- Its log ended with: `ninja: error: unknown target 'Card/my-tickey/build'`.

## Cause
A build command was run with an **unquoted** path that contains a space, e.g.

```bash
idf.py -B /Users/junxi/Documents/Project/E-Ink Card/my-tickey/build build
```

The shell splits arguments at spaces:
| Argument the shell produced              | What idf.py did with it                         |
|------------------------------------------|-------------------------------------------------|
| `-B /Users/junxi/Documents/Project/E-Ink` | used as the build directory → folder created    |
| `Card/my-tickey/build`                    | passed to ninja as a target → "unknown target"  |

## Fix
Deleted the stray folder (2026-12-11): `rm -rf ~/Documents/Project/E-Ink`.
The real build in `my-tickey/build/` was untouched.

## Prevention
- Run `idf.py build` from inside `my-tickey/` (no `-B` needed; it uses `./build`).
- If a path must be typed, quote it: `"/Users/junxi/Documents/Project/E-Ink Card/my-tickey"`.
- Optional: rename `E-Ink Card` → `E-Ink-Card` to remove the space for good
  (then rebuild so `build/` and `compile_commands.json` pick up the new path).
