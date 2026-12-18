import test from 'node:test';
import assert from 'node:assert/strict';
import { load } from './load.mjs';

const { __spotifyaoLib: SAO } = load(['lib/soundcloud.js']);
const t = { timeout: 2000 };

test('track links are accepted and cleaned', t, () => {
    assert.deepEqual({ ...SAO.parseSoundCloudUrl('https://soundcloud.com/a/b') }, { url: 'https://soundcloud.com/a/b' });
    assert.deepEqual({ ...SAO.parseSoundCloudUrl('  soundcloud.com/a/b?si=x&utm_source=y ') }, { url: 'https://soundcloud.com/a/b' });
    assert.deepEqual({ ...SAO.parseSoundCloudUrl('https://m.soundcloud.com/a/b') }, { url: 'https://soundcloud.com/a/b' });
    assert.deepEqual({ ...SAO.parseSoundCloudUrl('https://on.soundcloud.com/AbC123') }, { url: 'https://on.soundcloud.com/AbC123' });
});

test('sets are refused', t, () => {
    assert.deepEqual({ ...SAO.parseSoundCloudUrl('https://soundcloud.com/a/sets/b') }, { error: 'set' });
});

test('pages that are not a track are refused', t, () => {
    for (const u of ['https://soundcloud.com/a', 'https://soundcloud.com/a/likes', 'https://soundcloud.com/discover', 'https://soundcloud.com/a/tracks'])
        assert.deepEqual({ ...SAO.parseSoundCloudUrl(u) }, { error: 'notTrack' }, u);
});

test('anything else is invalid', t, () => {
    for (const u of ['hello', '', 'https://youtube.com/watch?v=x', 'https://soundcloud.com.evil.com/a/b'])
        assert.deepEqual({ ...SAO.parseSoundCloudUrl(u) }, { error: 'invalid' }, u);
});
