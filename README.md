# mod_sqs

This is a FreeSWITCH module that sends events and CDRs to Amazon SQS queues or Amazon SNS topics.

---

## Features
- Internal queue with circuit breaker mechanism
- Supports Events and CDRs via different profile types
- Supports parallel submissions
- Supports standard and FIFO SQS queues / SNS topics
- SNS Subject `freeswitch.<event_name>` plus filterable String attributes `switch_name` and `event_name`

---

## Dependencies
- curl development package (curl-devel, libcurl4-openssl-dev, etc.)
- FreeSWITCH development package (freeswitch-devel, libfreeswitch-dev, etc.)
- AWS SDK for C++ (`aws-cpp-sdk-core`, `aws-cpp-sdk-sqs`, and `aws-cpp-sdk-sns`), either built from the bundled `deps/aws-sdk-cpp` submodule or installed from your distribution's packages (aws-cpp-sdk-core-devel, aws-cpp-sdk-sqs-devel, aws-cpp-sdk-sns-devel, etc.)

---

## Build

The build system locates the AWS SDK and FreeSWITCH through pkg-config, so either build path below works.

### Option 1: Build the AWS SDK from the bundled submodule

```bash
# Clone the repository (with the AWS SDK submodule)
git clone --recurse-submodules https://github.com/dexotech/freeswitch_mod_sqs.git
cd freeswitch_mod_sqs

# Build the AWS SDK (SQS + SNS) into the repository root
cd deps/aws-sdk-cpp
mkdir build && cd build
cmake .. -DCMAKE_INSTALL_PREFIX=../../../ -DCMAKE_BUILD_TYPE=Release -DENABLE_TESTING=off -DAUTORUN_UNIT_TESTS=off -DBUILD_ONLY="sqs;sns"
cmake --build .
cmake --install .
cd ../../..

# Build the module against the SDK installed above.
# Point PKG_CONFIG_PATH at the directory the SDK .pc files were installed
export PKG_CONFIG_PATH=$PWD/lib/pkgconfig:lib64/pkgconfig/:$PKG_CONFIG_PATH
autoreconf -fi
./configure
make
```

### Option 2: Use distribution packages for the AWS SDK

```bash
# Install the required development packages from your distribution, e.g.:
#   RHEL/Fedora: dnf install aws-cpp-sdk-core-devel aws-cpp-sdk-sqs-devel aws-cpp-sdk-sns-devel freeswitch-devel
#   Debian/Ubuntu: apt install libcurl4-openssl-dev libfreeswitch-dev
# (AWS SDK packages are not available on every distribution; in that case use Option 1 to build from the submodule.)
git clone https://github.com/dexotech/freeswitch_mod_sqs.git
cd freeswitch_mod_sqs
autoreconf -fi
./configure
make
```

`./configure` finds the AWS SDK (aws-cpp-sdk-core, aws-cpp-sdk-sqs, aws-cpp-sdk-sns) and FreeSWITCH via pkg-config, so any installation location pkg-config can see works.
Set `PKG_CONFIG_PATH` if the `.pc` files live in a non-standard directory.

Useful configure options:
- `--with-modver=VER` — module version
- `--disable-assertions` — build without the assert function

Compiled mod_sqs.so will be in .libs directory after successful compilation.

---

## Configuration

Each profile in `sqs.conf` must set **exactly one** destination:

- `queue_url` — publish to an SQS queue
- `topic_arn` — publish to an SNS topic

```xml
<!-- SQS -->
<param name="queue_url" value="https://sqs.<region>.amazonaws.com/<account>/<queue>"/>

<!-- or SNS -->
<param name="topic_arn" value="arn:aws:sns:<region>:<account>:<topic>"/>
```

For FIFO SQS queues or FIFO SNS topics, set:

```xml
<param name="sqs_queue_type" value="fifo"/>
```

### SNS message metadata

SNS publishes include:

- **Subject:** `freeswitch.<event_name>` (e.g. `freeswitch.heartbeat`, `freeswitch.cdr`)
- **Message attributes (String):**
  - `switch_name` — FreeSWITCH switchname (`switch_core_get_switchname()`)
  - `event_name` — lowercased event name, or `cdr` for CDR profiles

Example subscription filter policy (`FilterPolicyScope` = `MessageAttributes`):

```json
{
  "switch_name": ["fs-prod-1"],
  "event_name": ["heartbeat", "cdr"]
}
```

### Message size

The module rejects payloads larger than **1 MiB**. SQS supports this size by default. SNS topics default to 256 KiB; to accept larger publishes, raise the topic attribute `MaximumMessageSize` (up to `1048576`). See [Publishing large messages with Amazon SNS](https://docs.aws.amazon.com/sns/latest/dg/large-message-payloads.html).

IAM needs `sqs:SendMessage` and/or `sns:Publish` for the destinations in use.

---

## AWS Credentials

The `access_key` and `secret_key` parameters in `config/sqs.conf.xml` are
optional. When both are set, they are used directly (explicit XML
credentials take precedence). When either is absent or empty, the AWS SDK
default credential provider chain is used instead, in this order:

- environment variables (`AWS_ACCESS_KEY_ID` / `AWS_SECRET_ACCESS_KEY`)
- shared credential file (`~/.aws/credentials`)
- IAM role (instance profile on EC2, container credentials, etc.)

---

## License
This code is licensed under the GNU General Public License version 3 or later (GPL-3.0-or-later).
See [LICENSE](LICENSE) for the full license text.
