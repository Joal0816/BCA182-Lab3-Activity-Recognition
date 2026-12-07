# Secret handling

`firmware/include/secrets.h` is local-only and ignored by Git. The template is
`firmware/include/secrets.example.h`.

## If a secret file was committed

The file was tracked before the current fix. Removing it from the working tree
does not remove it from Git history.

1. Rotate every value that was in the committed file: Wi-Fi password, MQTT
   username/password, and any broker token.
2. Back up the repository.
3. Rewrite history from a clean working tree:

   ```sh
   git filter-repo --path firmware/include/secrets.h --invert-paths
   ```

4. Re-add the remote and force-push the rewritten branches. Coordinate with any
   collaborator before force-pushing.
5. Verify that no commit still contains the file:

   ```sh
   git log --all --full-history -- firmware/include/secrets.h
   ```

Do not put real credentials in `secrets.example.h`, `env.example`, README, or
the MQTT bridge configuration.

## Local files

- `firmware/include/secrets.h` — Wi-Fi and MQTT settings.
- `.env*` — local deployment credentials; ignored.
- `services/mqtt_bridge/.env` — bridge credentials; ignored.

## History status (2026-12-07)

The only `firmware/include/secrets.h` blob in public history (commit `a285a61`)
contains placeholder values (`YOUR_WIFI_SSID`, `YOUR_WIFI_PASSWORD`) and no real
credentials. No rotation is required for that blob. The working copy is configured locally for a 2.4 GHz hotspot; the credential
stays in the ignored `secrets.h` and is not committed.
