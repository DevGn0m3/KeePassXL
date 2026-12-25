// KeePassXL's icon with the states that the extension shows in the browser's toolbar and in the pages
import { readFileSync } from 'node:fs';
import { join } from 'node:path';

const badge = (color, drawing) => `<circle cx="186" cy="186" r="66" fill="${color}" stroke="#fff" stroke-width="12"/>
<g fill="none" stroke="#fff" stroke-width="18" stroke-linecap="round" stroke-linejoin="round">${drawing}</g>`;

const badges = {
    normal: '',
    cross: badge('#d92d20', '<path d="M162 162l48 48M210 162l-48 48"/>'),
    bang: badge('#e07b00', '<path d="M186 152v40"/><path d="M186 220v1"/>'),
    locked: badge('#515c6b', '<path d="M168 182v-16a18 18 0 0 1 36 0v16"/><rect x="159" y="184" width="54" height="34" rx="4" fill="#fff"/>'),
};

export function iconSet(folder) {
    const read = (name) => readFileSync(join(folder, `${name}.svg`), 'utf8');
    const withBadges = (svg) => Object.fromEntries(
        Object.entries(badges).map(([state, drawing]) => [state, svg.replace('</svg>', () => `${drawing}</svg>`)]));
    return {
        colored: withBadges(read('keepassxc')),
        // Here the names are the browser's theme, and there the color of the icon
        dark: withBadges(read('keepassxc-monochrome-light')),
        light: withBadges(read('keepassxc-monochrome-dark')),
    };
}
