# Black Engine public showcase

The [official GitHub Pages site](https://kiacoder.github.io/black-engine/) publishes first-party source-derived information: development preview downloads, real Project Horizon gallery images, public benchmarks, sanitized bug towers, and latest public workflow metadata. It is not a physical GPU qualification report or a new downloadable engine release.

## Website structure

The [page directory](https://kiacoder.github.io/black-engine/site-map.html) lists 17 canonical public pages including the homepage, an interactive geometry lab, a native editor guide, detailed CI status and the new specialist pages:

- Technology: [architecture](https://kiacoder.github.io/black-engine/architecture.html), [Black Mesh](https://kiacoder.github.io/black-engine/black-mesh.html), [Black Horizon](https://kiacoder.github.io/black-engine/black-horizon.html), [platforms](https://kiacoder.github.io/black-engine/platforms.html), [project formats](https://kiacoder.github.io/black-engine/projects.html).
- Discover and create: [downloads](https://kiacoder.github.io/black-engine/download.html), [Project Horizon](https://kiacoder.github.io/black-engine/horizon.html), [getting started](https://kiacoder.github.io/black-engine/getting-started.html), [development roadmap](https://kiacoder.github.io/black-engine/roadmap.html), [contribute](https://kiacoder.github.io/black-engine/contribute.html).
- Evidence: [benchmarks](https://kiacoder.github.io/black-engine/benchmarks.html), [interactive issue register](https://kiacoder.github.io/black-engine/issues.html), and [CI](https://kiacoder.github.io/black-engine/ci.html).

Every page has shared navigation, unique descriptive metadata and static HTML content. The directory search and issue filters progressively enhance the complete no-JavaScript content. The Horizon page uses the twelve previously released genuine v63 captures and the silent 27-second still-image montage.

## Motion and interaction

The homepage animates the authentic cube-mark geometry using CSS 3D transforms, orbital rings, perspective and a cinematic backdrop. Scroll reveals, pointer tilt and interactive tower filtering retain the underlying accessible static HTML. A motion pause control and the operating system's reduced-motion preference stop decorative effects. Benchmark and issue cards remain available without animation.

The [interactive geometry lab](https://kiacoder.github.io/black-engine/geometry.html) is an original educational browser visualization. It is not Black Engine running in WebGL and is not included in engine benchmark results. The [native editor guide](https://kiacoder.github.io/black-engine/editor.html) describes source-build authoring and portable project formats.

## Search and AI discovery

- Every public HTML page has a descriptive unique title and description, absolute canonical URL and Open Graph/social sharing metadata. JSON-LD uses factual WebSite, WebPage and SoftwareSourceCode data without reviews or fabricated ratings.
- The [XML sitemap](https://kiacoder.github.io/black-engine/sitemap.xml) lists actual canonical project URLs. GitHub Pages project paths do not control the entire github.io origin's robots.txt. A sitemap and metadata help discovery but do not guarantee crawling, indexing, rich results or ranking.
- Content, headings, links and issue/benchmark descriptions are rendered as ordinary HTML before JavaScript. Images have text alternatives and explicit dimensions. The optional [AI-readable navigation guide](https://kiacoder.github.io/black-engine/llms.txt) links public source documentation and machine-readable data; it is not an indexing directive or ranking signal.
- See Google's official [SEO starter guide](https://developers.google.com/search/docs/fundamentals/seo-starter-guide), [title links](https://developers.google.com/search/docs/appearance/title-link) and [sitemap guidance](https://developers.google.com/search/docs/crawling-indexing/sitemaps/build-sitemap).

## Maintenance and verification

The public Pages workflow runs on relevant changes and hourly. The publisher reads only named public JSON registers and allowlisted existing gallery images, and retrieves public GitHub Actions workflow metadata. Private audit archives, engine runtime logs, credentials, raw captures and local paths must never be published.

Run the generators' self-tests and build a preview without fetching live CI data:

```powershell
python -B tools/render_public_seo.py
python -B tools/render_public_geometry_demo.py
python -B tools/render_public_site_pages.py
python -B tools/render_public_technology.py
python -B tools/render_public_discover.py --self-test
python -B tools/render_public_showcase.py --self-test
python -B tools/render_public_ci_status.py --self-test
python -B tools/render_public_showcase.py --preview build/website-preview/index.html
```

Check real desktop and narrow mobile rendering, the motion toggle, reduced-motion, issue search/filter, local page links and WebGL fallback. The CI snapshot is refreshed independently; a queued, failed, skipped or cancelled workflow is never represented as successful. Verify live URLs and deployed content after publication.
