#!/bin/bash

# Check that the benchmark's "bulk_direction" parameter selects the bulk
# operation that it names, and that other values are rejected.  The operations
# that the provider performed are read from margo's monitoring statistics.

set -e
set -o pipefail

if [ -z $srcdir ]; then
    echo srcdir variable not set.
    exit 1
fi

export LD_LIBRARY_PATH="$LD_LIBRARY_PATH:$PWD/src/.libs"

WORKDIR=$($MKTEMP -d)
BEDROCK_PID=
trap 'if [ -n "$BEDROCK_PID" ]; then kill $BEDROCK_PID; fi; rm -rf "$WORKDIR"' EXIT

# run the benchmark with the given bulk_direction against a new server
run_benchmark() {
    cat > $WORKDIR/server.json <<EOF
{
    "margo" : {
        "monitoring" : {
            "config" : {
                "filename_prefix" : "$WORKDIR/$1",
                "time_series" : { "disable" : true }
            }
        }
    },
    "libraries" : [
        "libquintain-bedrock.so",
        "libflock-bedrock-module.so"
    ],
    "providers" : [
        {
            "name" : "my_quintain_provider",
            "type" : "quintain",
            "provider_id" : 1,
            "dependencies": { "pool" : "__primary__" },
            "config" : {}
        },
        {
            "name" : "quintain_group",
            "type" : "flock",
            "provider_id" : 2,
            "dependencies": { "pool" : "__primary__" },
            "config": {
                "bootstrap": "self",
                "file": "$WORKDIR/$1.flock.json",
                "group": { "type": "centralized" }
            }
        }
    ]
}
EOF
    cat > $WORKDIR/benchmark.json <<EOF
{
    "duration_seconds" : 1,
    "bulk_direction" : "$1"
}
EOF

    MARGO_ENABLE_MONITORING=1 bedrock -c $WORKDIR/server.json na+sm:// &
    BEDROCK_PID=$!

    sleep 2

    status=0
    $TIMEOUT 60 src/quintain-benchmark -g $WORKDIR/$1.flock.json \
        -j $WORKDIR/benchmark.json -o $WORKDIR/$1.out || status=$?

    # the statistics file is written when the server shuts down
    if command -v bedrock-shutdown >& /dev/null; then
        bedrock-shutdown -f $WORKDIR/$1.flock.json na+sm://
    else
        kill $BEDROCK_PID
    fi
    wait $BEDROCK_PID || true
    BEDROCK_PID=

    return $status
}

# check_direction <bulk_direction> <expected operation> <other operation>
check_direction() {
    run_benchmark $1
    if ! grep -q "\"$2 " $WORKDIR/$1.*.stats.json; then
        echo "Error: bulk_direction \"$1\": the provider did not $2."
        exit 1
    fi
    if grep -q "\"$3 " $WORKDIR/$1.*.stats.json; then
        echo "Error: bulk_direction \"$1\": the provider did a $3."
        exit 1
    fi
}

check_direction pull "pull from" "push to"
check_direction push "push to" "pull from"

if run_benchmark sideways; then
    echo "Error: an invalid bulk_direction was accepted."
    exit 1
fi
