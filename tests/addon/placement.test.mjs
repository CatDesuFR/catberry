import test from 'node:test';
import assert from 'node:assert/strict';
import { load } from './load.mjs';

const { __spotifyaoLib: SAO } = load(['lib/placement.js']);
const t = { timeout: 2000 };
const rows = ids => ids.map(id => ({ uid: id, uri: 'spotify:track:' + id }));
const plain = v => JSON.parse(JSON.stringify(v));
const ids = merged => merged.map(r => (r.local ? 'L' + r.uid.slice(4) : r.uid)).join(',');
const L = (id, after, fallback = []) => ({ id, localUri: 'spotify:local:' + id, after, fallback });

test('a local song goes right after its song', t, () => {
    assert.equal(ids(SAO.placeLocal(rows(['a', 'b', 'c']), [L('1', 'b')])), 'a,b,L1,c');
});

test('a missing anchor falls back to the nearest earlier song', t, () => {
    assert.equal(ids(SAO.placeLocal(rows(['a', 'c']), [L('1', 'b', ['a'])])), 'a,L1,c');
});

test('no anchor left: top', t, () => {
    assert.equal(ids(SAO.placeLocal(rows(['a', 'b', 'c']), [L('1', 'x', ['y'])])), 'L1,a,b,c');
    assert.equal(ids(SAO.placeLocal(rows(['a']), [L('1', null)])), 'L1,a');
});

test('locals at the same spot keep their order', t, () => {
    assert.equal(ids(SAO.placeLocal(rows(['a', 'b']), [L('1', 'a'), L('2', 'a')])), 'a,L1,L2,b');
});

test('a local can sit after another local', t, () => {
    assert.equal(ids(SAO.placeLocal(rows(['a', 'b']), [L('2', 'sao:1'), L('1', 'a')])), 'a,L1,L2,b');
});

test('a local whose song was removed appears once, never lost', t, () => {
    const merged = SAO.placeLocal(rows(['a', 'c']), [L('1', 'b', ['a'])]);
    assert.equal(merged.filter(r => r.local).length, 1);
});

test('local rows carry their uri and a sao: uid', t, () => {
    const [row] = SAO.placeLocal(rows([]), [L('7', null)]);
    assert.deepEqual({ ...row }, { uid: 'sao:7', uri: 'spotify:local:7', local: true, localId: '7' });
});

test('anchorFor gives the row before the index and earlier fallbacks', t, () => {
    assert.deepEqual({ ...SAO.anchorFor(rows(['a', 'b', 'c']), 2) }, { after: 'b', fallback: ['a'] });
    assert.deepEqual({ ...SAO.anchorFor(rows(['a', 'b']), 0) }, { after: null, fallback: [] });
    const many = rows('abcdefghijklmn'.split(''));
    assert.equal(SAO.anchorFor(many, 14).fallback.length, 10);
});

test('playOrder keeps the merged order', t, () => {
    assert.deepEqual([...SAO.playOrder(SAO.placeLocal(rows(['a', 'b']), [L('1', 'a')]))], ['spotify:track:a', 'spotify:local:1', 'spotify:track:b']);
});

const merged = () => SAO.placeLocal(rows(['a', 'b']), [L('1', 'a')]); // a, L1, b

test('realLocation moves locations off local rows onto real ones', t, () => {
    assert.deepEqual(JSON.parse(JSON.stringify(SAO.realLocation(merged(), { before: { uid: 'sao:1' } }))), { before: { uid: 'b' } });
    assert.deepEqual(JSON.parse(JSON.stringify(SAO.realLocation(merged(), { after: { uid: 'sao:1' } }))), { after: { uid: 'a' } });
    const atEdges = SAO.placeLocal(rows(['a']), [L('1', null), L('2', 'a')]); // L1, a, L2
    assert.deepEqual(JSON.parse(JSON.stringify(SAO.realLocation(atEdges, { after: { uid: 'sao:1' } }))), { before: 'start' });
    assert.deepEqual(JSON.parse(JSON.stringify(SAO.realLocation(atEdges, { before: { uid: 'sao:2' } }))), { after: 'end' });
    assert.deepEqual(JSON.parse(JSON.stringify(SAO.realLocation(merged(), { after: { uid: 'b' } }))), { after: { uid: 'b' } });
});

test('anchorFromLocation places dragged local rows', t, () => {
    const m = SAO.placeLocal(rows(['a', 'b', 'c']), [L('1', 'a')]); // a, L1, b, c
    assert.deepEqual(plain(SAO.anchorFromLocation(m, { before: { uid: 'c' } }, ['sao:1'])), { after: 'b', fallback: ['a'] });
    assert.deepEqual(plain(SAO.anchorFromLocation(m, { after: 'end' }, ['sao:1'])), { after: 'c', fallback: ['b', 'a'] });
    assert.deepEqual(plain(SAO.anchorFromLocation(m, { before: 'start' }, ['sao:1'])), { after: null, fallback: [] });
    assert.deepEqual(plain(SAO.anchorFromLocation(m, { after: { uid: 'b' } }, ['sao:1'])), { after: 'b', fallback: ['a'] });
});
