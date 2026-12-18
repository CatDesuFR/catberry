import test from 'node:test';
import assert from 'node:assert/strict';
import { load } from './load.mjs';

const { __spotifyaoLib: SAO } = load(['lib/themes.js']);
const t = { timeout: 2000 };
const plain = x => JSON.parse(JSON.stringify(x));

test('reads the header comment of a theme', t, () => {
    const css = `/**
 * @name Translucence
 * @author CapnKitten
 * @description A translucent/frosted glass theme
 * @version 1.2
 * @credits Glass idea from someone;
 *   icons by someone else
 * @devnote Works best with the sidebar open.
 */
body { color: red }`;
    assert.deepEqual(plain(SAO.parseThemeMeta(css, 'translucence.theme.css')), {
        name: 'Translucence', author: 'CapnKitten', description: 'A translucent/frosted glass theme', version: '1.2',
        credits: 'Glass idea from someone;\nicons by someone else', devnote: 'Works best with the sidebar open.',
    });
});

test('a theme without a header is named after its file', t, () => {
    assert.deepEqual(plain(SAO.parseThemeMeta('body{}', 'My Theme.theme.css')), {
        name: 'My Theme', author: '', description: '', version: '', credits: '', devnote: '',
    });
    assert.equal(SAO.parseThemeMeta('/* @name */ x', 'a.css').name, 'a');
});

test('only the first comment counts', t, () => {
    const m = SAO.parseThemeMeta('a{}\n/** @name Later */', 'x.css');
    assert.equal(m.name, 'x');
});
