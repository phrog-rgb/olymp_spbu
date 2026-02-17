# -*- coding: utf-8 -*-

import csv
import os

ADDR_ABBREV = {
    "въ.": "ул.",
    "у.": "д.",
    "щс.": "кв.",
    "йб.": "пр.",
    "жю.": "пер.",
    "ржс.": "б-р",
    "вшг.": "пл.",
    "ъ.": "пр.",
}

SAFE_ABBREV = [
    "ул.", "д.", "кв.", "пр.", "пер.", "б-р", "пл.", "ш."
]

# РАСШИРЕННЫЙ КЛЮЧ ПОДСТАНОВКИ
ADDR_SUBST = {

    "а": "а",
    "б": "р",
    "в": "у",
    "г": "г",
    "д": "д",
    "е": "е",
    "ё": "ё",
    "ж": "п",
    "з": "з",
    "и": "и",
    "й": "п",
    "к": "к",
    "л": "л",
    "м": "м",
    "н": "н",
    "о": "о",
    "п": "п",
    "р": "б",
    "с": "в",
    "т": "т",
    "у": "д",
    "ф": "ф",
    "х": "х",
    "ц": "ц",
    "ч": "ч",
    "ш": "ш",
    "щ": "к",
    "ъ": "л",
    "ы": "ы",
    "ь": "ь",
    "э": "э",
    "ю": "е",
    "я": "я",

}

RU_LOWER = "абвгдеёжзийклмнопрстуфхцчшщъыьэюя"
RU_UPPER = RU_LOWER.upper()


def subst_char(c):

    if c in ADDR_SUBST:
        return ADDR_SUBST[c]

    if c in RU_UPPER:
        low = c.lower()
        if low in ADDR_SUBST:
            return ADDR_SUBST[low].upper()

    return c


def decrypt_address(addr):

    if not addr:
        return addr

    s = addr

    for enc, dec in ADDR_ABBREV.items():
        s = s.replace(enc, dec)

    markers = {}
    i = 0

    for abbr in SAFE_ABBREV:

        while abbr in s:
            marker = f"@@{i}@@"
            markers[marker] = abbr
            s = s.replace(abbr, marker, 1)
            i += 1

    s = "".join(subst_char(c) for c in s)

    for marker, abbr in markers.items():
        s = s.replace(marker, abbr)

    return s


def main():

    base = os.path.dirname(os.path.abspath(__file__))

    input_path = os.path.join(base, "Задание-3-данные.csv")
    output_path = os.path.join(base, "Задание-3-результат.csv")

    key = (
        "Адрес: моноалфавитная подстановка | "
        "Телефон: SHA-1 | "
        "Email: генерация"
    )

    rows = []

    with open(input_path, encoding="utf-8") as f:

        reader = csv.DictReader(f, delimiter=";")

        fieldnames = list(reader.fieldnames) + ["Ключ_шифрования"]

        for row in reader:

            new = dict(row)

            new["Адрес"] = decrypt_address(row["Адрес"])

            new["Ключ_шифрования"] = key

            rows.append(new)

    with open(output_path, "w", encoding="utf-8", newline="") as f:

        writer = csv.DictWriter(f, fieldnames=fieldnames, delimiter=";")

        writer.writeheader()

        writer.writerows(rows)

    print("Готово")


if __name__ == "__main__":
    main()
