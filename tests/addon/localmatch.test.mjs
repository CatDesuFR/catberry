import test from 'node:test';
import assert from 'node:assert/strict';
import { load } from './load.mjs';

const { __spotifyaoLib: SAO } = load(['lib/localmatch.js']);
const track = (name, artist, ms, uri) => ({ uri, name, artists: [{ name: artist }], duration: { milliseconds: ms } });
const tracks = [
    track("you don't love me - pupsies", '', 118000, 'spotify:local:::you:118'),
    track('Song', 'Artist A', 200000, 'spotify:local:Artist+A::Song:200'),
    track('Song', 'Artist B', 200000, 'spotify:local:Artist+B::Song:200'),
];

test('matches by title, artist and length', { timeout: 2000 }, () => {
    assert.equal(SAO.matchLocalTrack(tracks, { title: 'Song', artist: 'Artist B', durationMs: 200400 }), 'spotify:local:Artist+B::Song:200');
});

test('a file without tags matches its file name', { timeout: 2000 }, () => {
    assert.equal(SAO.matchLocalTrack(tracks, { title: '', artist: '', durationMs: 118300, fileName: "you don't love me - pupsies.mp3" }), 'spotify:local:::you:118');
});

test('length more than 1.5 s off does not match', { timeout: 2000 }, () => {
    assert.equal(SAO.matchLocalTrack(tracks, { title: 'Song', artist: 'Artist A', durationMs: 202000 }), null);
});

test('nothing with that title', { timeout: 2000 }, () => {
    assert.equal(SAO.matchLocalTrack(tracks, { title: 'Other', artist: 'Artist A', durationMs: 200000 }), null);
});
