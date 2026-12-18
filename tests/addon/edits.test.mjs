import test from 'node:test';
import assert from 'node:assert/strict';
import { load } from './load.mjs';

const { __spotifyaoLib: SAO } = load(['lib/edits.js']);
const t = { timeout: 2000 };

test('a video as long as the song is fine, longer is not', t, () => {
    assert.equal(SAO.durationOk(180000, 180000), true);
    assert.equal(SAO.durationOk(179000, 180000), true);
    assert.equal(SAO.durationOk(180001, 180000), false);
});

test('the too-long message gives both lengths', t, () => {
    assert.equal(SAO.tooLongMessage(181000, 180000), "That video is 3:01, longer than the song (3:00). Pick one that's the same length or shorter.");
    assert.equal(SAO.tooLongMessage(65400, 9000), "That video is 1:05, longer than the song (0:09). Pick one that's the same length or shorter.");
});

test('an empty edit field keeps the original', t, () => {
    assert.equal(SAO.editedText('Orig', { title: '' }, 'title'), 'Orig');
    assert.equal(SAO.editedText('Orig', { title: 'New' }, 'title'), 'New');
    assert.equal(SAO.editedText('Orig', undefined, 'title'), 'Orig');
});

test('video covers loop in step with the song', t, () => {
    assert.equal(SAO.videoTime(2000, 3000), 2);
    assert.equal(SAO.videoTime(5000, 3000), 2);
    assert.equal(SAO.videoTime(6000, 3000), 0);
    assert.equal(SAO.videoTime(1000, 0), 0);
});

test('image ids from spotify: and https urls', t, () => {
    assert.equal(SAO.imageId('spotify:image:ab67616d00001e02aa'), 'ab67616d00001e02aa');
    assert.equal(SAO.imageId('https://i.scdn.co/image/ab67616d00001e02aa'), 'ab67616d00001e02aa');
    assert.equal(SAO.imageId(''), null);
});
