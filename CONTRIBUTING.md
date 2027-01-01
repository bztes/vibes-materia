# Contributing

## Development

```sh
pnpm install
pnpm dev        # http://localhost:5173
```

The web interface devices serve themselves is a SvelteKit app of its own in [device-ui/](device-ui/); plugins add widgets to it from their `ui/` folder. To work on it without a device, with the API mocked from the `stories.ts` files:

```sh
pnpm dev:ui     # http://localhost:5174
```

To build and run the image locally: `docker build -t ghcr.io/bztes/vibes-materia . && docker compose up -d` (http://localhost:3000).

Point a runner's `APP_URL` at the dev server to build firmware, see [runner/](runner/).

## Checks

```sh
pnpm check
pnpm lint
pnpm test
```

## Changesets

Every change gets a changeset with one short sentence:

```sh
pnpm changeset
```

Merging the release PR tags the version and publishes the Docker image to GHCR.
