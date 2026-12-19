import { defineConfig } from 'vitepress'
import { groups, title } from '../scripts/reference.js'

const repo = 'https://github.com/BlackAndBlue95/KorokCore'

// reference pages are made from the headers, so their edit link opens the header; the theme runs this in the browser,
// so it can't use anything from this file
function editLink({ filePath }: { filePath: string }) {
  const base = 'https://github.com/BlackAndBlue95/KorokCore/edit/main/'
  const page = filePath.match(/^reference\/(\w+)\.md$/)?.[1]
  if (!page || page === 'index') return `${base}docs/${filePath}`
  return `${base}include/${page === 'kc' ? 'kc.h' : `kc/${page}.h`}`
}

export default defineConfig({
  lang: 'en-GB',
  title: 'KorokCore',
  description: 'A plugin loader and modding API for The Legend of Zelda: Tears of the Kingdom 1.2.1 and 1.4.3.',
  base: '/KorokCore/',
  cleanUrls: true,
  head: [['link', { rel: 'icon', type: 'image/svg+xml', href: '/KorokCore/leaf.svg' }]],

  markdown: {
    container: {
      tipLabel: 'Tip',
      warningLabel: 'Careful',
      dangerLabel: 'This can crash the game',
      infoLabel: 'Note',
      detailsLabel: 'Details',
    },
  },

  themeConfig: {
    logo: { light: '/logo-light-still.svg', dark: '/logo-dark-still.svg', alt: 'KorokCore' },
    siteTitle: false,

    nav: [
      { text: 'Install', link: '/install' },
      { text: 'Write a plugin', link: '/plugins/first-plugin' },
      { text: 'Reference', link: '/reference/' },
    ],

    sidebar: [
      {
        text: 'Playing',
        items: [
          { text: 'Installing KorokCore', link: '/install' },
          { text: 'When a plugin does not load', link: '/troubleshooting' },
        ],
      },
      {
        text: 'Writing plugins',
        items: [
          { text: 'Your first plugin', link: '/plugins/first-plugin' },
          { text: 'Hooks', link: '/plugins/hooks' },
          { text: 'Settings', link: '/plugins/settings' },
          { text: 'Save data', link: '/plugins/saves' },
          { text: 'Game time', link: '/plugins/time' },
          { text: 'How KorokCore starts', link: '/plugins/startup' },
          { text: 'Limits', link: '/plugins/limits' },
        ],
      },
      {
        text: 'Reference',
        items: [
          { text: 'Conventions', link: '/reference/' },
          ...groups.map(([text, pages]) =>
            pages.length === 1
              ? { text: title(pages[0]), link: `/reference/${pages[0]}` }
              : { text, collapsed: true, items: pages.map(page => ({ text: title(page), link: `/reference/${page}` })) },
          ),
        ],
      },
    ],

    socialLinks: [{ icon: 'github', link: repo }],
    editLink: { pattern: editLink, text: 'Edit this page on GitHub' },
    search: { provider: 'local' },
    outline: { level: [2, 3], label: 'On this page' },
  },
})
