# Parking system

A TCP server that charges vehicles for parking, a database with prices and customer
records, and a command-line program that changes prices and parking lot locations
while the server runs.

## Install and start

The programs run on Linux. They need a C and C++ compiler, Make and SQLite:

```sh
sudo apt install build-essential libsqlite3-dev
```

Build everything and start the database and the server as systemd services of the
current user:

```sh
./scripts/start.sh
```

To start them at every boot of the computer too, use `./scripts/start.sh --boot`.

Stop them with `./scripts/stop.sh`. With `--remove` it also removes the services, so
they do not start at boot anymore.

To run the programs in two terminals instead, build with `make` and start
`build/local/parking-db` and `build/local/parking-server`. Ctrl+C stops them.

The server listens on port 5000. `-p <port>` selects another port for one run.

## Change prices and parking lots

```sh
cd build/local
./parking-price-updater add    --city "Tel Aviv" --lot Dizengoff --lat 32.0779 --lon 34.7741 --radius 150 --price 0.25
./parking-price-updater update --city "Tel Aviv" --lot Dizengoff --price 0.30
./parking-price-updater update --city "Tel Aviv" --lot Dizengoff --lat 32.0785 --lon 34.7750
./parking-price-updater remove --city "Tel Aviv" --lot Dizengoff
./parking-price-updater list
./parking-price-updater customers
```

`update` changes only the given values. City and lot name together identify a lot and
cannot contain a comma or a double quote. Prices are per minute. `list` and
`customers` print columns separated by tabs.

| Exit code | Meaning |
| --- | --- |
| 0 | Done; the server already uses the change |
| 1 | Rejected, for example an unknown lot |
| 2 | Wrong arguments; nothing was saved |
| 3 | Saved, but not applied yet. A stopped database applies it at its next start |
| 4 | The operation failed; see the log |

## Try the server

```sh
nc 127.0.0.1 5000
START 32.0779 34.7741
END
```

## Configuration

All programs read `config/parking.conf`, which describes each setting. `-c <file>`
selects another file. The default location is set when building:
`make CONFIG_PATH=/etc/parking/parking.conf`.

## Logs

Each program writes UTC timestamps and the levels ERROR, WARNING and INFO to its own
file in `var/log` and to the systemd journal:

```sh
journalctl -t parking-server -p warning
journalctl -t parking-db --since today
journalctl -t parking-price-updater
```

`log_level` in the CONFIG file sets the lowest recorded level.

## Architecture

| Part | Folder | Language |
| --- | --- | --- |
| TCP server | `src` | C++17 |
| Database process | `db` | C++17 |
| Price updater | `price_updater` | C11 |
| Shared code | `common` | C11 and C++17 |

A price change goes through these steps:

1. The price updater checks the arguments and appends a line to `var/price_updates.csv`.
2. It sends SIGHUP to the database process, which it finds through the locked file
   `var/parking-db.pid`.
3. The database process applies all new lines to SQLite, copies the prices to shared
   memory, and writes `var/prices.csv`.
4. The price updater sees the result in the database and reports it.

A parking event goes the other way. The server adds each start and end to a queue in
shared memory. The database process reads the queue every `db_sync_interval_ms` and
stores the events. The server never waits for SQLite.

The server owns the shared memory. At shutdown it waits for the database to read the
queue, then removes the memory. If the database is not running, the memory stays until
the events are stored or the computer restarts. A robust process-shared mutex protects
it. Every change becomes visible with one write after the new data is complete, so a
process that dies halfway leaves the previous state. At startup the server loads
`var/prices.csv`, so it can work before the database.

### Database

`var/next_session_id` holds the next free session id, so ids always increase, also when
the clock is set back. Do not delete this file while you keep the database.

`var/parking.db` is an SQLite file. Only the database process writes to it.

- `prices`: one row per parking lot with city, name, center, radius and price.
- `customer_data`: one row per parking session with customer, GPS position, lot, price,
  start, end, duration, fee and status (ACTIVE, COMPLETED or INTERRUPTED).
- `conflicting_events`: start and end events that do not match the stored session with the
  same id. This table is normally empty. Each entry is also logged as an error.
- `price_updates`: the result of every price change. It makes sure that each change is
  applied only once.

Prices and fees are whole numbers of the smallest currency unit, agorot for ILS.

### Price update file

`var/price_updates.csv` is the audit trail of price changes and is only appended to:

```text
seq,time,operation,city,lot,lat,lon,radius,price
1,2026-12-12T18:47:26.120Z,add,Tel Aviv,Dizengoff,32.0779000,34.7741000,150.00,0.25
2,2026-12-12T18:50:02.480Z,update,Tel Aviv,Dizengoff,,,,0.30
```

The file has no header line. An empty field means "not changed". `seq` counts up from
1. The updater locks the file while it writes. Lines that are not valid are logged
and skipped.

## TCP protocol

Requests and replies are single lines of text that end with a newline.

| Request | Reply |
| --- | --- |
| `START <latitude> <longitude>` | `OK PARKING_STARTED lat=32.077900 lon=34.774100` |
| `END` | `OK PARKING_ENDED duration_sec=125 price=0.75 currency=ILS` |

Spaces, one comma, or both separate the coordinates.

| Error reply | Reason |
| --- | --- |
| `ERROR INVALID_START`, `ERROR INVALID_END` | The arguments are wrong |
| `ERROR UNKNOWN_COMMAND` | The command does not exist |
| `ERROR REQUEST_TOO_LONG` | The line is longer than 2046 bytes; the connection closes within about 2 seconds |
| `ERROR NO_PARKING_LOT` | No parking lot contains the position |
| `ERROR PARKING_ALREADY_STARTED` | The customer already has an active session |
| `ERROR NO_ACTIVE_PARKING` | The customer has no active session |
| `ERROR DATABASE_BUSY` | The event queue is full; the session did not change |
| `ERROR SERVER_SESSION_CAPACITY` | Too many active sessions |

## Design decisions

- **Customer:** the IPv4 address of the TCP connection. Devices behind one NAT address
  share an identity.
- **Parking lot:** the lot whose radius contains the position, the edge included. When
  lots overlap, the nearest center is chosen.
- **Partial minutes:** every started minute is charged, and at least one minute.
- **Price changes while parked:** the price at the start applies, also when the lot is
  moved or removed.
- **END without START, second START:** rejected; nothing changes.
- **START without END:** the session stays ACTIVE. Active sessions are kept in the
  server's memory, so a server restart ends them and the database marks them
  INTERRUPTED without a fee.
- **Duration:** measured with the monotonic clock, so clock changes do not affect fees.

## Tests

```sh
make ut
```

This runs the C and C++ unit tests in `test/unit` and the Python tests, which start the
real programs with temporary files and separate shared memory.

## Build for the laptop and the BeagleBone

| Command | Result |
| --- | --- |
| `make` | Programs for this computer in `build/local` |
| `make beaglebone` | Programs for the BeagleBone in `build/beaglebone` |

Both commands build all three programs. The BeagleBone build runs on the laptop and
needs the ARM compiler and the SQLite source, which have to be installed once:

```sh
sudo apt install g++-arm-linux-gnueabihf
./scripts/get-sqlite.sh
```

The BeagleBone programs are linked statically, so they do not depend on library
versions on the board. Their default CONFIG file is
`/opt/parking/config/parking.conf`. Copy the files to these folders on the board:

| On the laptop | On the board |
| --- | --- |
| `build/beaglebone/parking-server`, `parking-db`, `parking-price-updater` | `/opt/parking/bin/` |
| `config/parking.conf` | `/opt/parking/config/` |

The programs create `/opt/parking/var` for their data, so their user needs write
access to `/opt/parking`.

You can also copy the project to the board and run `make` there. It then builds for
the board itself, as on the laptop.

`CROSS_COMPILE`, `BOARD_CFLAGS`, `SQLITE_DIR` and `CONFIG_PATH` can be set on the
command line, for example `make beaglebone CONFIG_PATH=/etc/parking/parking.conf`.

## Code documentation

Run `doxygen` in this folder and open `build/doc/html/index.html`.
