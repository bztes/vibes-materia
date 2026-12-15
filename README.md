# Materia

Configure, build and flash ESP32 firmware for Matter hubs and devices from the browser.

## Setup

Download [compose.yaml](compose.yaml) and [.env.example](.env.example) as `.env` next to it, set `ORIGIN` there, then start it with `docker compose up -d` and open `ORIGIN`.

| Variable   | Description                                                                              |
| ---------- | ---------------------------------------------------------------------------------------- |
| `ORIGIN`   | **Required.** The URL Materia is opened with, e.g. `http://server:3000`.                 |
| `DATA_DIR` | Host path of Materia's state (SQLite database and firmware artifacts). Default `./data`. |

Materia only works under `ORIGIN`: sign-in links point to it, and form submissions from any other URL fail with 403.

The first account you create is the admin. Under **Admin**, set the public URL that devices use to reach the app.

### Signing in

There are no passwords. Sign in with a passkey (add one under **Settings**; needs https or `localhost`) or with a sign-in link sent by email (set up the mail server under **Admin → Settings → Email**). Without a mail server, the link is written to the server log instead: `docker compose logs materia`.

### Build runners

Firmware is compiled by runners ([runner/](runner/)). A runner only makes outgoing calls, so it may sit behind NAT. Add one under **Admin → Build runners** to get its token, then on the app host or another machine:

```sh
cd runner
cp .env.example .env   # fill in every field
docker compose up -d
```

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md).

---

Vibe coded.
