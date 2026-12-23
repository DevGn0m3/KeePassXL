#!/usr/bin/env python3
"""Rebuild the indigenous and ancient language wordlists in share/wordlists.

Downloads openly licensed lexicons, keeps dictionary forms (no names, numbers
or loanwords marked as such), and reduces them to a-z so that they can be typed
on any keyboard. Sources and licenses are listed in COPYING.

    utils/xl-build-wordlists.py [cache directory]
"""
import collections
import glob
import pathlib
import re
import subprocess
import sys
import tempfile
import unicodedata

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "share" / "wordlists"
MIN_LENGTH, MAX_LENGTH = 3, 12

SPECIAL = {
    "ß": "ss", "æ": "ae", "œ": "oe", "þ": "th", "ð": "d", "ø": "o", "đ": "d", "ł": "l", "ŋ": "ng",
    "ı": "i", "ɨ": "i", "ʉ": "u", "ƕ": "hw", "ȝ": "g", "ƿ": "w", "β": "b", "ʃ": "x", "ɲ": "nh", "ɣ": "g",
}
GREEK = {
    "α": "a", "β": "b", "γ": "g", "δ": "d", "ε": "e", "ζ": "z", "η": "e", "θ": "th", "ι": "i", "κ": "k",
    "λ": "l", "μ": "m", "ν": "n", "ξ": "x", "ο": "o", "π": "p", "ρ": "r", "σ": "s", "ς": "s", "τ": "t",
    "υ": "y", "φ": "ph", "χ": "kh", "ψ": "ps", "ω": "o",
}


def romanize_greek(word):
    word = unicodedata.normalize("NFD", word.lower())
    rough = "\u0314" in word[:4]
    word = "".join(c for c in word if not unicodedata.combining(c))
    word = re.sub("γ(?=[γκξχ])", "ν", word)
    word = re.sub("(?<=[αεηο])υ", "u", word)
    word = "".join(GREEK.get(c, c) for c in word)
    if rough:
        word = "rh" + word[1:] if word.startswith("r") else "h" + word
    return word


def plain(word):
    """Same rules as WordListImporter::toPlainLetters. None if it can't be reduced."""
    out = ""
    for c in unicodedata.normalize("NFKD", word.lower()):
        category = unicodedata.category(c)
        if "a" <= c <= "z":
            out += c
        elif c in SPECIAL:
            out += SPECIAL[c]
        elif c == "ʔ" or category[0] in "MP" or category in ("Lm", "Sk"):
            continue
        else:
            return None
    return out


def lexc(repo, sections):
    """Dictionary forms in the given sections of an Apertium lexicon."""
    path = glob.glob(f"{repo}/*.lexc")[0]
    section = None
    for line in open(path, encoding="utf-8"):
        if line.startswith("LEXICON"):
            section = line.split()[1]
            continue
        if section not in sections or line.startswith("!") or "LOAN" in line.upper() or ":" not in line:
            continue
        lemma = line.split(":")[0].strip()
        if "%" in lemma.replace("%'", "").replace("%’", "") or " " in lemma or "<" in lemma:
            continue
        yield lemma.replace("%", "")


def unimorph(repo, language):
    for line in open(f"{repo}/{language}", encoding="utf-8"):
        lemma = line.split("\t")[0].strip()
        if lemma and lemma == lemma.lower():
            yield lemma


def treebank(*repos):
    for repo in repos:
        for path in glob.glob(f"{repo}/*.conllu"):
            for line in open(path, encoding="utf-8"):
                f = line.rstrip("\n").split("\t")
                if len(f) != 10 or f[3] in ("PUNCT", "NUM", "PROPN", "SYM", "X"):
                    continue
                if "Foreign=Yes" in f[5] or re.search(r"Lang=(?!nhi|azz)", f[9]):
                    continue
                if not re.search(r"[*\d_()=\-.?]", f[2]):
                    yield f[2]


UD = "UniversalDependencies/UD_"
SOURCES = {
    "quechua": (["apertium/apertium-quz"], lambda r: lexc(
        r, {"NombresGenero", "Nombres", "NombresDerivados", "AdjetivosGenero", "Adjetivos", "AdjetivosDerivados",
            "Preadjetivos", "Adverbios-Temp", "Adverbios", "VerbosTrans", "VerbosIntrans", "VerbosMov"})),
    "guarani": (["apertium/apertium-grn"], lambda r: lexc(r, {"Nouns", "VerbsIv", "Verbs", "Adjectives", "Adverbs"})),
    "kiche": (["apertium/apertium-quc"], lambda r: lexc(r, {"Nouns", "Adjectives", "Adverbs", "TVʼ", "IVʼ"})),
    "aymara": (["unimorph/aym"], lambda r: unimorph(r, "aym")),
    "nahuatl": ([UD + "Western_Sierra_Puebla_Nahuatl-ITML", UD + "Highland_Puebla_Nahuatl-ITML"], treebank),
    "bororo": ([UD + "Bororo-BDT"], treebank),
    "tupinamba": ([UD + "Tupinamba-TuDeT"], treebank),
    "latin": (["unimorph/lat"], lambda r: unimorph(r, "lat")),
    "ancient-greek": (["unimorph/grc"], lambda r: map(romanize_greek, unimorph(r, "grc"))),
    "gothic": (["unimorph/got"], lambda r: unimorph(r, "got")),
    "old-norse": (["unimorph/non"], lambda r: unimorph(r, "non")),
    "old-english": (["unimorph/ang"], lambda r: unimorph(r, "ang")),
    "akkadian": ([UD + "Akkadian-RIAO", UD + "Akkadian-PISANDUB"], treebank),
}


def clone(repo, cache):
    target = cache / repo.split("/")[1]
    if not target.exists():
        subprocess.run(["git", "clone", "-q", "--depth", "1", f"https://github.com/{repo}", str(target)], check=True)
    return str(target)


def main():
    cache = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp())
    spanish = set((OUT / "es.wordlist").read_text().split())
    american = {"quechua", "guarani", "kiche", "aymara", "nahuatl", "bororo", "tupinamba"}
    for name, (repos, extract) in SOURCES.items():
        stats = collections.Counter()
        words = set()
        for word in extract(*[clone(r, cache) for r in repos]):
            reduced = None if re.search(r"\s", word) else plain(word)
            if not reduced or not MIN_LENGTH <= len(reduced) <= MAX_LENGTH:
                stats["dropped"] += 1
            elif name in american and reduced in spanish:
                stats["spanish"] += 1
            else:
                words.add(reduced)
        (OUT / f"{name}.wordlist").write_text("\n".join(sorted(words)) + "\n")
        print(f"{name:14} {len(words):6} words", dict(stats))


if __name__ == "__main__":
    main()
