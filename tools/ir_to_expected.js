// Turns timeline fixtures of the app Scorelio (not in this repository), which
// hold what is played as OpenSheetMusicDisplay's model has it, into the plain
// rows test_osmd reads.
//
//   node ir_to_expected.js <folder of *.ir.json> <output folder>
'use strict';

const fs = require('fs');
const path = require('path');

const millionths = (v) => Math.round(v * 1e6);

// OSMD's ArticulationEnum, as the names test_osmd gives them.
const ARTICULATIONS = ['accent', 'strong', 'soft', 'strong', 'strong', 'strong',
  'staccato', 'staccatissimo', 'spiccato', 'tenuto'];

// What is played beside the notes themselves, a line for each.
function facts(ir) {
  const m = ir.measures;
  const out = [];
  const add = (...words) => out.push(words.join(' '));
  const place = (measure, offset) => `${measure}+${millionths(offset)}`;
  const at = (absolute) => {
    let i = 0;
    while (i + 1 < m.absoluteW.length &&
        m.absoluteW[i + 1] <= absolute + 1e-6) i++;
    return place(i, absolute - m.absoluteW[i]);
  };
  const percussion = new Set(ir.percussionParts);
  const note = (i) => ir.notes.slice(i * ir.noteStride, (i + 1) * ir.noteStride);
  const ref = (i) => {
    const [measure, container, part, key] = note(i);
    const onset = ir.containerW[m.containerStart[measure] + container];
    return `${part}:${place(measure, onset)}:${percussion.has(part) ? 'x' : key}`;
  };
  const refs = (list) => list.map(ref).sort().join(',') || '-';

  ir.partPrograms.forEach((p, i) => {
    if (percussion.has(i)) add('instrument', i, 'percussion');
    else add('instrument', i, p, ir.partBanks[i], ir.partVolumes[i] ?? '-');
  });
  for (let i = 0; i < ir.notes.length / ir.noteStride; i++) {
    const [, , part, , , , tuplet, stroke, bits, slide] = note(i);
    if (percussion.has(part)) continue;
    const names = new Set(ARTICULATIONS.filter((_, b) => bits & (1 << b)));
    if (tuplet || stroke || names.size) {
      add('tone', ref(i), tuplet, millionths(stroke), [...names].sort().join(',') || '-');
    }
    if (slide >= 0) {
      const s = ir.glissandos[slide];
      add('slide', ref(i), s.endKey, s.style, s.easing);
    }
  }
  for (const a of ir.arpeggios) add('arpeggio', a.dir < 0 ? 'down' : 'up', refs(a.notes));
  for (const p of ir.tremoloPairs) add('alternation', refs(p.first), refs(p.second));
  for (const g of ir.graces) {
    add('graces', g.after, g.slash, millionths(g.writtenW), g.entries.map(refs).join('/'),
      refs(g.main), g.mainW === null ? '-' : millionths(g.mainW), g.mainTuplet);
  }
  ir.lyricNotes.forEach((n, i) => add('lyric', ref(n), ir.lyricWords[i], ir.lyricTexts[i]));
  for (const d of ir.dynamics) {
    if (d.dynamic) {
      for (const word of String(d.dynamic.text ?? '').split(/\s+/)) {
        if (word) add('dynamic', d.part, at(d.w), word);
      }
      if (d.dynamic.sound > 0) add('loudness', d.part, at(d.w), millionths(d.dynamic.sound));
    }
    if (d.wedge) {
      // Not its end: OSMD ignores the offset of a stop, and takes one after the
      // last note of a measure to stand at that note.
      add('wedge', d.part, at(d.w), d.wedge.dir < 0 ? 'softer' : 'louder');
    }
  }
  add('starts', millionths(ir.originalBpm));
  ir.tempoMap.forEach((list, i) => {
    for (const t of list) add('tempo', place(i, t.offsetW), millionths(t.bpm));
  });
  ir.swing.forEach((s, i) => s && add('swing', i, s.unit, s.ratio));
  ir.harmonies.forEach((list, i) => {
    for (const h of list) {
      add('chord', place(i, h.offsetW), h.r, h.b, h.k || '-',
        h.d.map((d) => `${d.t}${d.v}${d.a < 0 ? '' : '+'}${d.a}`).join(',') || '-');
    }
  });
  ir.flow.forEach((f, i) => {
    const words = [];
    if (f.startRepeat) words.push('repeat');
    if (f.endRepeat !== null) words.push(`back${f.endRepeat}`);
    if (f.endingStart !== null) words.push(`ending${f.endingStart.join(',')}`);
    if (f.endingStop) words.push('endingStop');
    for (const w of ['segno', 'coda', 'fine', 'toCoda']) if (f[w]) words.push(w);
    if (f.jump !== null) words.push(f.jump);
    if (words.length) add('flow', i, ...words);
  });
  for (const s of ir.sections) add('section', s.measure, s.label);
  return out;
}

const [from, to] = process.argv.slice(2);
for (const file of fs.readdirSync(from).filter((f) => f.endsWith('.ir.json'))) {
  const { score, ir } = JSON.parse(fs.readFileSync(path.join(from, file), 'utf8'));
  if (typeof score !== 'string') continue; // Hand-made cases without a score.
  const m = ir.measures;
  const rows = [];
  for (const p of ir.percussionParts) rows.push(['percussion', p]);
  m.durationW.forEach((w, i) => rows.push(['measure', m.absoluteW[i], w]));
  for (let i = 0; i < ir.notes.length; i += ir.noteStride) {
    const [measure, container, part, key, length, tied] = ir.notes.slice(i, i + 6);
    const onset = ir.containerW[m.containerStart[measure] + container];
    rows.push(['note', part, measure, onset, key, length, tied]);
  }
  for (const f of facts(ir)) rows.push(['fact', f.replace(/\s+/g, ' ').trim()]);
  fs.writeFileSync(
    path.join(to, path.basename(score, '.musicxml') + '.expected.txt'),
    rows.map((r) => r.join(' ')).join('\n') + '\n',
  );
}
