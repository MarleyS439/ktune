// SPDX-License-Identifier: LicenseRef-KTune-Proprietary
.pragma library

// Lower case, without accents: "Área" and "area" are the same search.
function fold(value) {
    return String(value ?? "").normalize("NFD").replace(/[̀-ͯ]/g, "").toLowerCase();
}

// True when every word of the query appears somewhere in the fields.
function matches(query, fields) {
    const words = fold(query).split(/\s+/).filter(w => w !== "");
    if (words.length === 0) {
        return true;
    }
    const text = fold(fields.join("\n"));
    return words.every(w => text.includes(w));
}

// Sorted copy: numbers from largest to smallest, text from A to Z.
function sorted(list, field) {
    return Array.from(list).sort((a, b) => typeof a[field] === "number"
        ? b[field] - a[field]
        : fold(a[field]).localeCompare(fold(b[field])));
}

function count(list, test) {
    let n = 0;
    for (const item of list) {
        if (test(item)) {
            ++n;
        }
    }
    return n;
}
