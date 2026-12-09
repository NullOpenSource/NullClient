<p align="center">
  <a href="README.md"><img src="data/countryflags/GB.png" width="40" height="20" alt="English"> <strong>English</strong></a>
  &nbsp;&nbsp;
  <a href="README_TR.md"><img src="data/countryflags/TR.png" width="40" height="20" alt="Türkçe"> <strong>Türkçe</strong></a>
  &nbsp;&nbsp;
  <a href="README_RU.md"><img src="data/countryflags/RU.png" width="40" height="20" alt="Русский"> <strong>Русский</strong></a>
</p>

<div align="center">

# Null

**From mathematical models to real-time decisions.**

Physics simulation, numerical methods, motion planning and learning experiments built on DDNet.

**C++20 · Discrete-time simulation · Computational geometry · Constrained optimization · Reinforcement learning**

[Download](https://nullclient.fun) · [Project story](docs/PROJECT_STORY_EN.md) · [Mathematical architecture](#mathematical-architecture) · [Build](#build) · [Validation](#validation-and-limitations) · [Attribution](#origin-contributions-and-license)

<br>

<a href="https://nullclient.fun"><img src="https://img.shields.io/badge/DOWNLOAD_NULL_4.2-nullclient.fun-10B981?style=for-the-badge&logo=windows&logoColor=white&labelColor=0F172A" alt="Download Null Client 4.2 on nullclient.fun" height="38"></a>

</div>

<table align="center">
<tr>
<td align="center" width="33%"><strong>MODEL</strong><br><sub>Vector geometry<br>Discrete dynamics</sub></td>
<td align="center" width="33%"><strong>PLAN</strong><br><sub>Constrained search<br>Learning experiments</sub></td>
<td align="center" width="33%"><strong>VERIFY</strong><br><sub>Reproducible checks<br>Real-time budgets</sub></td>
</tr>
</table>


---

As a mathematics student, I wanted to answer a question beyond writing down a formula: **Can I predict the next state of a physical system, compare several possible futures, and finish the calculation while the decision is still useful?**

Null is my personal engineering project around that question. A two-dimensional, discrete-time game provides a concrete setting in which vectors, numerical reasoning, probability and optimization have to coexist with memory ownership, computation budgets, imperfect information and user input.

This is **a modified DDNet/Teeworlds client, not an original game engine or an official DDNet release**. It includes movement automation, target-directed control and decision systems that can affect interactions with other players. These capabilities can change competitive fairness. An educational purpose does not remove that effect or override server rules: experiments belong on your own maps, in local environments, or on servers that explicitly permit them.

## Engineering scope

| Area | Question | Approach in the code |
| --- | --- | --- |
| State prediction | Where does an input sequence end after several ticks? | Detached world snapshots advanced using the engine's physics |
| Motion planning | How can safety, progress and user intent be considered together? | Candidate sequences, finite-horizon rollouts, weighted costs and safety conditions |
| Geometric reasoning | Is a direction clear, and can a trajectory reach a point? | Vector operations, intersection tests, quadratic solutions and explicit degenerate cases |
| Route search | Is a short-looking path actually traversable? | A weighted map graph, A* search and diagonal corner checks |
| Learning experiments | How do learned behavior and accidental success differ? | Categorical actor–critic, PPO-clip, Adam, separate evaluation and checkpoints |
| Real-time execution | Can unnecessary work be removed without changing the question? | State reuse, bounded jobs, active-data filtering and SIMD |
| Inspection | Why was a decision selected? | Replay tools, diagnostic records and candidate-path visualization |

These are implemented areas, not guarantees of universal correctness, global optimality or performance above that of human players.

## Mathematical architecture

### 1. State is more than position

Position and velocity are only part of a useful prediction. Contact state, input, rope attachment, nearby entities, timers and server physics settings can also affect the next tick. A conceptual description is:

$$
{\Large \mathbf{s}_{t+1}=F(\mathbf{s}_t,\mathbf{u}_t,\mathcal{M},\boldsymbol{\theta}).}
$$

Here, state $\mathbf{s}_t$ evolves under input $\mathbf{u}_t$, map $\mathcal{M}$ and physics parameters $\boldsymbol{\theta}$. This describes the simulation layer rather than quoting one engine equation. Collisions and state transitions make $F$ generally nonlinear.

Calling the whole project “complex matrix calculations” would therefore be incomplete. **Vector geometry, piecewise dynamics, numerical stability and time-constrained decision-making** are central. Matrix–vector operations are especially explicit in the learning module.

### 2. Prediction is not selection

A predicted result does not automatically make an action desirable. Progress toward a target may carry too much momentum toward danger. Staying still may minimize immediate risk while completely defeating the player's intention. Surviving the planning horizon may leave no viable continuation immediately afterward.

The planner treats terminal position error, the direction of terminal velocity, time in hazardous regions, resource use, deviation from the player's input and continuation safety as distinct considerations. Comparing costs does not replace safety conditions.

```mermaid
flowchart LR
    A[Live state] --> B[Detached simulation state]
    B --> C[Candidate input sequences]
    C --> D[Physics rollouts]
    D --> E[Risk and continuation checks]
    E --> F[Cost comparison]
    F --> G[Selected short action]
    G --> A
```

This is finite-horizon planning repeated with updated information. It neither sees the entire future nor exhaustively explores every possibility.

### 3. Analytical solutions need numerical care

Trajectory calculations use quadratic equations; directional comparisons use dot products and angular relationships. A negative discriminant means no solution under the selected model. Near-zero horizontal displacement makes an ordinary division inappropriate, while near-zero curvature becomes a separate straight-line case.

The implementation therefore distinguishes vertical directions, nearly zero curvature, positive travel time and cancellation when subtracting nearby numbers. Rationalizing a root expression illustrates an important numerical lesson: algebraically equivalent formulas need not be equally reliable in floating-point arithmetic.

An analytically reachable point must still be checked against map geometry and the simulated physical state. Solving an equation does not remove an intervening wall.

### 4. A route is not a physical guarantee

Graph edges need not cost only their Euclidean length. Descending, climbing and moving by attachment can have different costs. A* combines those costs with a heuristic lower-bound estimate, while corner checks reject diagonal cuts that a character cannot fit through.

This proposes a route; actual movement dynamics still determine whether its parts can be executed. **Geometric connectivity and physical reachability are different properties.**

### 5. Linear algebra in the learning module

The experimental policy uses 132 observation components, a hidden layer of 24 units and separate decision/value calculations. Its hidden layer has the familiar form:

$$
{\Large \mathbf{h}=\tanh(W_1\mathbf{x}+\mathbf{b}_1).}
$$

Subsequent calculations turn that representation into action distributions and a state value. Matrices are stored as flat arrays, making memory layout explicit without changing the mathematical operation.

The training implementation includes PPO-clip, Adam, gradient checks and a separation between training and evaluation. A latest-training checkpoint preserves optimizer progress; a best-evaluated checkpoint records a selected evaluation result. Repeatedly restoring the latter is not equivalent to continuing training.

This remains an experimental framework. The repository does not establish a policy that consistently generalizes to long unseen courses or finishes them faster than human players.

## Real-time engineering

A correct answer that arrives after the relevant input has changed is not enough. Decision latency, computation cost and decision quality must be considered together.

Performance work looks for redundant preparation and execution before simply shrinking the search. Examples include detaching world-copy relationships, reusing prepared state, avoiding unnecessary work on inactive timers and applying SIMD to suitable comparisons. Skipping an inactive lane is materially different from skipping a required state transition.

These techniques do not imply a fixed FPS improvement on every machine. This README makes no universal speed percentage, perfect-protection or zero-error claim.

## Download

<p>
  <a href="https://nullclient.fun">
    <img src="https://img.shields.io/badge/DOWNLOAD_NULL_4.2-nullclient.fun-10B981?style=for-the-badge&logo=windows&logoColor=white&labelColor=0F172A" alt="Download Null Client 4.2 on nullclient.fun" height="36">
  </a>
</p>

Prebuilt Windows x64 packages are distributed through the official website: **[nullclient.fun](https://nullclient.fun)**. Sign in with a free account to download the latest open-source release from the member panel (no license key, subscription, or payment required).

If you prefer building directly from source, follow the steps below.

## Build

Core tools: a C++20 compiler, CMake, Ninja, Python 3 and a compatible Rust toolchain. See the [platform build guide](docs/BUILDING.md) and the preserved [upstream README](UPSTREAM_README.md) for dependencies and original DDNet instructions.

From the repository root:

```sh
git clone --recurse-submodules https://github.com/NullOpenSource/NullClient.git
cd NullClient
git submodule update --init --recursive
cmake -S . -B build/open-source -G Ninja -DCMAKE_BUILD_TYPE=Release -DNULL_OPEN_SOURCE=ON -DNULL_TIER=elite -DNULL_EDITION=full -DDOWNLOAD_GTEST=OFF -DAUTOUPDATE=OFF -DVULKAN=OFF
cmake --build build/open-source --target game-client
```

On Windows, use a Visual Studio developer terminal. The executable is `build/open-source/DDNet.exe`; runtime libraries and game data must also be preserved when packaging. Other platforms may use different output names and dependency installation steps. Windows Release is the configuration verified in this preparation.

`NULL_OPEN_SOURCE=ON` selects the standalone variant with all gameplay modules available without an account, while preserving the old packaging paths. The option defaults to OFF in this development repository, so the explicit ON flag matters. Availability of the licensing service is not a condition for playing this variant.

## Responsible use

A short notice appears on first use and before every main server connection. Turkish, English and Russian are selectable on that same screen, and the selection updates the interface language. The connection request, including its server password, is retained and resumed only after explicit acknowledgement. Canceling does not connect. The notice is neither permission to disregard server rules nor a safety guarantee.

## Usage reporting and the service boundary

While the standalone client is running, it can send a basic usage report approximately every two minutes. Its payload contains a protocol version and an active flag. It does not include an account name, password, device identifier, game-server address, map or movement input. The receiving infrastructure can still observe the source IP of the connection.

Reporting can be disabled through Diagnostics or `null_usage_stats 0`. A disabled report, timeout or server error does not prevent gameplay or calculations.

The website and reporting backend are not included in this repository and remain private. The returned counter estimates recently reporting networks; it is not proof of distinct people, authenticated accounts or unmodified clients. Embedding a secret in an open client would not make the software a trusted measurement device.

## Validation and limitations

- The standalone Windows Release client has been built. A small [C++ probe](scripts/tests/null_offline_checks.cpp) checks account-free permissions, local simulation settings and independence from the licensing lifecycle.
- A [connection-notice probe](scripts/tests/null_usage_notice_checks.cpp) covers first use, repeated requests, cancellation, password preservation and one-shot resumption.
- [Broader regression sources](scripts/tests/) are available for physics and decision scenarios. Their presence does not mean every test runs in every build.
- Prediction is limited by the local model, available state and physics parameters. Latency, unknown inputs and server-specific behavior introduce uncertainty.
- A finite search budget does not guarantee a global optimum. Success in one evaluation does not establish generalization of a learned policy.
- This preparation does not constitute a new in-game/PvP verification of every module.

Useful bug reports include build options, a reproducible local/map scenario, steps and the expected versus observed result. Do not include passwords, real account identifiers or private records.

## Origin, contributions and license

The underlying engine and ecosystem belong to the DDNet, DDRace and Teeworlds contributors. My work here comprises additions, experiments and integration on top of that foundation; I do not claim authorship of the entire base.

The project developer is **[Jorse](https://github.com/aliumutidiz)**. AI-assisted tools have also been used in code and documentation preparation. This is not presented as an entirely unaided work; the methods should be judged by how understandable, testable and explicitly bounded they are.

The Null Avoid / God Mode / Never Die / Hands-Off survival engine is licensed under GNU GPLv3+ ([LICENSE_GPLv3.txt](LICENSE_GPLv3.txt)), and all other original Null additions are licensed under the zlib License (see [LICENSE_NULL.txt](LICENSE_NULL.txt) for the exact per-file breakdown; complete compiled binaries containing the survival engine are distributed under GPLv3). Existing upstream copyright and distribution terms remain in [license.txt](license.txt). Data, fonts, images and third-party components can have separate terms. This modified distribution must not be presented as the official DDNet client. Making the standalone variant free does not remove attribution obligations.
