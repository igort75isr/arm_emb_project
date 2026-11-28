# Parking TCP Server

TCP parking server starter project, written in C. It accepts multiple
non-blocking TCP clients and tracks a simple start/end parking session by the
client's IPv4 address. Pricing and database persistence are not implemented.

## Build

Build for the computer running the build:

```sh
make
# or
make BOARD=local
```

Cross-compile for a BeagleBone AM335x board:

```sh
make BOARD=beaglebone
```

The BeagleBone target uses `arm-linux-gnueabihf-gcc` by default and emits
`build/beaglebone/parking-server`. Override the toolchain prefix if needed:

```sh
make BOARD=beaglebone CROSS_COMPILE=arm-linux-gnueabihf-
```

The local executable is `build/local/parking-server`. Local and cross-compiled
objects are kept in separate build directories. Run `make clean` to remove both.

Run the local integration scenarios with:

```sh
make ut
```

This builds a separate `build/local-ut/parking-server` with `LOCAL_UT` record
support enabled, then runs the Python tests under `test/`. The tests stop any
running instance of that same executable before starting an isolated server
instance for each scenario. Test records are written as JSON Lines to a
temporary file per scenario; when running the UT build manually, the default
record path is `build/local-ut/ut_records.jsonl`. Set
`LOCAL_UT_RECORD_FILE` to override it.

## Run and test locally

Start the server (use `Ctrl+C` to stop it):

```sh
./build/local/parking-server
```

The default listening port is `5000`; choose another port with `-p` if needed:

```sh
./build/local/parking-server -p 5001
```

Connect from another terminal with netcat:

```sh
nc 127.0.0.1 5000
START 37.7749 -122.4194
END
```

Each command must end with a newline. A start returns `OK PARKING_STARTED`.
An end returns elapsed whole seconds. Since pricing is not configured yet, the
end response says `price=UNCONFIGURED currency=UNSET`. Invalid commands receive
an explicit `ERROR` response.

## Agreed behavior

- A `START <latitude> <longitude>` line contains the parking location.
- An `END` line ends that client's active parking session.
- The server identifies clients using the IPv4 address reported by the TCP
  connection; it does not trust an IP supplied in the request.
- Elapsed duration is measured by the server's monotonic clock.
- Each parking area is represented by a center coordinate and radius.
- The database needs parking-area/pricing data and customer parking records.
- Pricing must support changes, including adding and removing prices.

## Implementation plan

1. Add database tables for parking-area circles, city prices, and parking
   sessions; add initialization and dynamic price-management operations.
2. Match start coordinates to an area, persist the session, and acknowledge it.
3. Match the end request to the active session, calculate duration and fee,
   persist the result, and return it.
4. Test multiple clients, invalid/partial messages, circle boundaries, and
   price changes.

Sessions are keyed by the observed client IP address, so multiple devices
behind the same NAT currently share an identity. A device/session identifier
should be added to the protocol before deploying beyond local exercises.
