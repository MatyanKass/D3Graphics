#include "d3/physics/water.h"

#include <algorithm>
#include <cmath>

namespace d3::phys {

namespace {
constexpr float kDry = 1e-5f;        // m: thinner than this is a dry bottom
constexpr float kRippleSpeed = 0.26f; // m/s: capillary-gravity waves of 1-3 cm travel at ~0.23-0.3

// Largest magnitude of a row of numbers. Eight running values: one alone waits for the one before it at every number.
float largest(const std::vector<float>& a) {
    float m[8] = {};
    const size_t n = a.size(), whole = n - n % 8;
    const float* __restrict v = a.data();
    for (size_t i = 0; i < whole; i += 8)
        for (int k = 0; k < 8; ++k) {
            const float x = std::fabs(v[i + k]);
            m[k] = m[k] < x ? x : m[k];
        }
    for (size_t i = whole; i < n; ++i) m[0] = std::max(m[0], std::fabs(v[i]));
    return *std::max_element(m, m + 8);
}
}

void WaterTank::init(const WaterTankDesc& d) {
    d_ = d;
    dx_ = d.sizeX / float(d.nx);
    dz_ = d.sizeZ / float(d.nz);
    size_t n = size_t(d.nx) * d.nz;
    h_.assign(n, d.restDepth);
    u_.assign(size_t(d.nx + 1) * d.nz, 0.0f);
    w_.assign(size_t(d.nx) * (d.nz + 1), 0.0f);
    fx_ = u_; fz_ = w_; un_ = u_; wn_ = w_;
    r_.assign(n, 0.0f); rv_.assign(n, 0.0f); dh_.assign(n, 0.0f);
    shown_.assign(n, d.restDepth);
    first_ = true;
    maxSpeed_ = 0;
    drops_.clear();
}

void WaterTank::reset() { init(d_); }

float WaterTank::volume() const {
    double s = 0;
    for (float v : h_) s += v;
    s *= double(dx_) * dz_;
    for (const Droplet& d : drops_) s += 4.18879 * double(d.r) * d.r * d.r;
    return float(s);
}

float WaterTank::kineticEnergy() const {
    const int nx = d_.nx, nz = d_.nz;
    double e = 0;
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            float uc = 0.5f * (u_[size_t(j) * (nx + 1) + i] + u_[size_t(j) * (nx + 1) + i + 1]);
            float wc = 0.5f * (w_[size_t(j) * nx + i] + w_[size_t(j + 1) * nx + i]);
            e += 0.5 * h_[size_t(j) * nx + i] * (uc * uc + wc * wc);
        }
    return float(e * dx_ * dz_);
}

void WaterTank::poke(float x, float z, float radius, float depthChange) {
    const int nx = d_.nx, nz = d_.nz;
    double removed = 0;
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            float px = (i + 0.5f) * dx_ - d_.sizeX * 0.5f - x, pz = (j + 0.5f) * dz_ - d_.sizeZ * 0.5f - z;
            float q = (px * px + pz * pz) / (radius * radius);
            if (q >= 1) continue;
            float k = (1 - q) * (1 - q);
            float& h = H(i, j);
            float nh = std::max(kDry, h - depthChange * k);
            removed += h - nh;
            h = nh;
        }
    float add = float(removed / double(h_.size()));  // displaced water goes everywhere else
    for (float& h : h_) h += add;
}

// The loops below are written for the compiler to do several cells at once: rows by pointer, no branches, a missing
// neighbour replaced by the row itself (its difference is zero). Divisions are the dearest thing here on a phone (ten
// cycles for four cells), so a cell of the momentum loops has one: the drag  fr = 0.25 + 6e-6 / hm^2 + 0.025 |u| / hm
// (viscous bottom, turbulent) in  v / (1 + dt fr)  is multiplied out by hm^2.
void WaterTank::substep(float dt, float g, float ax, float az, float yawRate, float yawAccel) {
    const int nx = d_.nx, nz = d_.nz;
    const size_t un = size_t(nx) + 1;
    const float hx = d_.sizeX * 0.5f, hz = d_.sizeZ * 0.5f;
    const float dx = dx_, dz = dz_;
    const float w2 = yawRate * yawRate;
    const float perDx = 1.0f / dx, perDz = 1.0f / dz;
    const float still = 1.0f + dt * 0.25f, viscous = dt * 6e-6f, turbulent = dt * 0.025f;
    auto larger = [](float a, float b) { return a < b ? b : a; };
    // ---- momentum: pressure gradient + body force + advection + friction ----
    for (int j = 0; j < nz; ++j) {
        const float* __restrict h = &h_[size_t(j) * nx];
        const float* __restrict u = &u_[size_t(j) * un];
        const float* __restrict below = j > 0 ? u - un : u;
        const float* __restrict above = j < nz - 1 ? u + un : u;
        const float* __restrict w0 = &w_[size_t(j) * nx];
        const float* __restrict w1 = w0 + nx;
        float* __restrict out = &un_[size_t(j) * un];
        const float z = (j + 0.5f) * dz - hz;
        for (int i = 1; i < nx; ++i) {
            const float hl = h[i - 1], hr = h[i], uc = u[i];
            const float x = i * dx - hx;
            // rotating frame about +Y: centrifugal + Euler (Coriolis is tiny at these speeds, kept anyway)
            const float wc = 0.25f * (w0[i - 1] + w0[i] + w1[i - 1] + w1[i]);
            const float body = ax + w2 * x - yawAccel * z + 2.0f * yawRate * wc;
            // upwind advection u du/dx + w du/dz
            const float dl = uc - u[i - 1], dr = u[i + 1] - uc, db = uc - below[i], da = above[i] - uc;
            const float dudx = (uc > 0 ? dl : dr) * perDx;
            const float dudz = (wc > 0 ? db : da) * perDz;
            const float hm = larger(0.5f * (hl + hr), 1e-3f);
            float v = uc + dt * (-g * (hr - hl) * perDx + body - uc * dudx - wc * dudz);
            // a dry cell has nothing to give (water may still flow into it)
            v = ((hl <= kDry) & (v > 0)) ? 0.0f : v;
            v = ((hr <= kDry) & (v < 0)) ? 0.0f : v;
            out[i] = v * hm * hm / (still * hm * hm + turbulent * std::fabs(uc) * hm + viscous);
        }
    }
    for (int j = 1; j < nz; ++j) {
        const float* __restrict h1 = &h_[size_t(j) * nx];
        const float* __restrict h0 = h1 - nx;
        const float* __restrict w = &w_[size_t(j) * nx];
        const float* __restrict below = w - nx;
        const float* __restrict above = w + nx;
        const float* __restrict u1 = &u_[size_t(j) * un];
        const float* __restrict u0 = u1 - un;
        float* __restrict out = &wn_[size_t(j) * nx];
        const float z = j * dz - hz;
        auto cells = [&](int from, int to, const float* __restrict left, const float* __restrict right) {
            for (int i = from; i < to; ++i) {
                const float hl = h0[i], hr = h1[i], wc = w[i];
                const float x = (i + 0.5f) * dx - hx;
                const float uc = 0.25f * (u0[i] + u0[i + 1] + u1[i] + u1[i + 1]);
                const float body = az + w2 * z + yawAccel * x - 2.0f * yawRate * uc;
                const float db = wc - below[i], da = above[i] - wc, dl = wc - left[i], dr = right[i] - wc;
                const float dwdz = (wc > 0 ? db : da) * perDz;
                const float dwdx = (uc > 0 ? dl : dr) * perDx;
                const float hm = larger(0.5f * (hl + hr), 1e-3f);
                float v = wc + dt * (-g * (hr - hl) * perDz + body - wc * dwdz - uc * dwdx);
                v = ((hl <= kDry) & (v > 0)) ? 0.0f : v;
                v = ((hr <= kDry) & (v < 0)) ? 0.0f : v;
                out[i] = v * hm * hm / (still * hm * hm + turbulent * std::fabs(wc) * hm + viscous);
            }
        };
        cells(0, 1, w, nx > 1 ? w + 1 : w);
        cells(1, nx - 1, w - 1, w + 1);
        if (nx > 1) cells(nx - 1, nx, w - 1, w);
    }
    // speed limit keeps the explicit scheme inside its CFL bound whatever the input
    const float vmax = 0.45f * std::min(dx, dz) / dt;
    auto limit = [vmax](float* __restrict to, const float* __restrict from, int n) {
        for (int i = 0; i < n; ++i) {
            const float v = from[i], lo = v < -vmax ? -vmax : v;
            to[i] = lo > vmax ? vmax : lo;
        }
    };
    for (int j = 0; j < nz; ++j) limit(&u_[size_t(j) * un + 1], &un_[size_t(j) * un + 1], nx - 1);
    limit(&w_[size_t(nx)], &wn_[size_t(nx)], (nz - 1) * nx);
    maxSpeed_ = std::max(largest(u_), largest(w_));  // the outer faces are walls and stay zero
    // ---- continuity: upwind fluxes, limited so no cell gives away more than it holds ----
    for (int j = 0; j < nz; ++j) {
        const float* __restrict h = &h_[size_t(j) * nx];
        const float* __restrict u = &u_[size_t(j) * un];
        float* __restrict f = &fx_[size_t(j) * un];
        f[0] = f[nx] = 0;
        for (int i = 1; i < nx; ++i) {
            const float hl = h[i - 1], hr = h[i];
            f[i] = u[i] * (u[i] > 0 ? hl : hr) * dz;  // m^3/s
        }
    }
    std::fill(fz_.begin(), fz_.begin() + nx, 0.0f);
    std::fill(fz_.end() - nx, fz_.end(), 0.0f);
    for (int j = 1; j < nz; ++j) {
        const float* __restrict h1 = &h_[size_t(j) * nx];
        const float* __restrict h0 = h1 - nx;
        const float* __restrict w = &w_[size_t(j) * nx];
        float* __restrict f = &fz_[size_t(j) * nx];
        for (int i = 0; i < nx; ++i) {
            const float hl = h0[i], hr = h1[i];
            f[i] = w[i] * (w[i] > 0 ? hl : hr) * dx;
        }
    }
    const float cellArea = dx * dz, perArea = 1.0f / cellArea, hold = cellArea / dt;
    // The limiter goes cell by cell, as each cut changes the neighbour's sum. But a cut only makes a sum smaller: rows
    // up to the first cell that gives away too much are right as they are, and mostly there is no such cell.
    for (int j = 0; j < nz; ++j) {
        float* fx = &fx_[size_t(j) * un];
        float* f0 = &fz_[size_t(j) * nx];
        float* f1 = f0 + nx;
        const float* h = &h_[size_t(j) * nx];
        auto pos = [](float v) { return 0.0f < v ? v : 0.0f; };
        auto given = [&](int i) { return pos(-fx[i]) + pos(fx[i + 1]) + pos(-f0[i]) + pos(f1[i]); };
        int over = 0;
        for (int i = 0; i < nx; ++i) over |= int(given(i) > h[i] * hold);
        if (!over) continue;
        for (int i = 0; i < nx; ++i) {
            const float out = given(i), have = h[i] * hold;
            if (out > have && out > 0) {
                const float k = have / out;
                if (fx[i] < 0) fx[i] *= k;
                if (fx[i + 1] > 0) fx[i + 1] *= k;
                if (f0[i] < 0) f0[i] *= k;
                if (f1[i] > 0) f1[i] *= k;
            }
        }
    }
    for (int j = 0; j < nz; ++j) {
        const float* __restrict fx = &fx_[size_t(j) * un];
        const float* __restrict f0 = &fz_[size_t(j) * nx];
        const float* __restrict f1 = f0 + nx;
        float* __restrict rate = &dh_[size_t(j) * nx];
        float* __restrict h = &h_[size_t(j) * nx];
        for (int i = 0; i < nx; ++i) {
            const float div = fx[i + 1] - fx[i] + f1[i] - f0[i];
            const float r = -div * perArea, nh = h[i] + dt * r;
            rate[i] = r;
            h[i] = 0.0f < nh ? nh : 0.0f;
        }
    }
}

void WaterTank::rippleStep(float dt, float jolt) {
    const int nx = d_.nx, nz = d_.nz;
    const float c2 = kRippleSpeed * kRippleSpeed;
    const float perDx2 = 1.0f / (dx_ * dx_), perDz2 = 1.0f / (dz_ * dz_), fade = 1.0f / (1.0f + dt * 3.5f);
    auto row = [&](std::vector<float>& a, int j) { return &a[size_t(std::clamp(j, 0, nz - 1)) * nx]; };
    for (int j = 0; j < nz; ++j) {
        const float* __restrict r = row(r_, j);
        const float* __restrict r0 = row(r_, j - 1);
        const float* __restrict r1 = row(r_, j + 1);
        const float* __restrict d = row(dh_, j);
        const float* __restrict d0 = row(dh_, j - 2);
        const float* __restrict d1 = row(dh_, j + 2);
        float* __restrict v = row(rv_, j);
        auto cell = [&](int i, int left, int right, int left2, int right2, float kick) {
            const float c = r[i];
            const float lap = (r[left] + r[right] - 2 * c) * perDx2 + (r0[i] + r1[i] - 2 * c) * perDz2;
            // source: the part of dh/dt its neighbourhood does not share (steep fronts, wall slaps)
            const float src = d[i] - 0.25f * (d[left2] + d[right2] + d0[i] + d1[i]);
            v[i] = (v[i] + (dt * (c2 * lap + 1.2f * src - 60.0f * c) + kick)) * fade;  // weak restoring term keeps the mean at zero
        };
        auto edge = [&](int i, float kick) {
            cell(i, std::max(i - 1, 0), std::min(i + 1, nx - 1), std::max(i - 2, 0), std::min(i + 2, nx - 1), kick);
        };
        if (jolt > 0) {
            for (int i = 0; i < nx; ++i) edge(i, jolt * (rng_.uniform() - 0.5f));
        } else {
            for (int i = 0; i < std::min(2, nx); ++i) edge(i, 0.0f);
            for (int i = 2; i < nx - 2; ++i) cell(i, i - 1, i + 1, i - 2, i + 2, 0.0f);
            for (int i = std::max(2, nx - 2); i < nx; ++i) edge(i, 0.0f);
        }
    }
    {
        const float* __restrict h = h_.data();
        float* __restrict r = r_.data();
        float* __restrict v = rv_.data();
        for (size_t k = 0, n = r_.size(); k < n; ++k) {
            const float a = r[k] + dt * v[k], lo = a < -0.0008f ? -0.0008f : a, c = lo > 0.0008f ? 0.0008f : lo;
            const bool dry = h[k] <= 4 * kDry;
            r[k] = dry ? 0.0f : c;
            v[k] = dry ? 0.0f : v[k];
        }
    }
    double mean = 0;
    for (float r : r_) mean += r;
    float m = float(mean / double(r_.size()));
    for (float& r : r_) r -= m;
}

void WaterTank::step(float dt, vec3 gravity, float yawRate) {
    if (dt <= 0) return;
    dt = std::min(dt, 0.05f);
    if (first_) { prevG_ = gravity; prevYaw_ = yawRate; first_ = false; }
    // Effective gravity pressing the water onto the bottom. In free fall (or when the
    // container is pulled down faster than gravity) it tends to zero: the heightfield
    // cannot leave the bottom, so keep a small positive value and let the surface float.
    float g = clampf(-gravity.y, 0.6f, 45.0f);
    float ax = clampf(gravity.x, -40.0f, 40.0f), az = clampf(gravity.z, -40.0f, 40.0f);
    yawRate = clampf(yawRate, -12.0f, 12.0f);
    float yawAccel = clampf((yawRate - prevYaw_) / dt, -150.0f, 150.0f);
    vec3 dg = gravity - prevG_;
    float jolt = length(dg);  // m/s^2 change over this step
    prevG_ = gravity;
    prevYaw_ = yawRate;

    const float hmax = largest(h_);
    float c = std::sqrt(g * std::max(hmax, 1e-3f)) + maxSpeed_;
    float dtMax = 0.35f * std::min(dx_, dz_) / c;
    int n = std::clamp(int(std::ceil(dt / dtMax)), 1, 40);
    float sdt = std::min(dt / float(n), dtMax);  // past the cap the water runs in slow motion rather than blow up
    for (int k = 0; k < n; ++k) substep(sdt, g, ax, az, yawRate, yawAccel);

    // ripples: fixed small step for the faster of the two wave families
    float rdtMax = 0.4f * std::min(dx_, dz_) / kRippleSpeed;
    int rn = std::clamp(int(std::ceil(dt / rdtMax)), 1, 16);
    float jo = jolt > 1.5f ? std::min(jolt, 40.0f) * 1.2e-4f : 0.0f;  // a jolt roughens the whole surface
    for (int k = 0; k < rn; ++k) rippleStep(dt / float(rn), k == 0 ? jo : 0.0f);
    time_ += dt;
    spray(dt, gravity);
    publish();
}

// ---- Droplets -------------------------------------------------------------------
// The height field cannot leave the bottom or overturn. Water that would is handed to
// ballistic droplets: where the surface shoots up faster than it can stay attached
// (wall slaps, colliding fronts), and everywhere when the effective gravity points away
// from the bottom (the tray is yanked down or tossed). Droplets fly in the tray frame
// under the same effective gravity, bounce off the glass, and give their water back
// where they land. Volume moves between the two representations, none is lost.
float WaterTank::takeWater(int ci, int cj, float want) {
    const int nx = d_.nx, nz = d_.nz;
    const float cellArea = dx_ * dz_;
    // taken evenly from a disc around the cell, so no pit is left behind
    float got = 0;
    const int rad = 3;
    float sum = 0;
    for (int j = cj - rad; j <= cj + rad; ++j)
        for (int i = ci - rad; i <= ci + rad; ++i)
            if (i >= 0 && j >= 0 && i < nx && j < nz) sum += H(i, j);
    if (sum <= 0) return 0;
    float k = std::min(want / (sum * cellArea), 0.5f);
    for (int j = cj - rad; j <= cj + rad; ++j)
        for (int i = ci - rad; i <= ci + rad; ++i)
            if (i >= 0 && j >= 0 && i < nx && j < nz) {
                float take = H(i, j) * k;
                H(i, j) -= take;
                got += take * cellArea;
            }
    return got;
}

void WaterTank::emit(int i, int j, float volume, vec3 vel) {
    if (drops_.size() >= kMaxDroplets || volume <= 0) return;
    float got = takeWater(i, j, volume);
    if (got < 2e-9f) { // not worth a droplet: give it back
        H(i, j) += got / (dx_ * dz_);
        return;
    }
    Droplet d;
    d.r = std::cbrt(got * 0.2387324f);  // V = 4/3 pi r^3
    d.p = vec3((i + 0.5f) * dx_ - d_.sizeX * 0.5f, H(i, j) + d.r, (j + 0.5f) * dz_ - d_.sizeZ * 0.5f);
    d.v = vel;
    drops_.push_back(d);
}

void WaterTank::spray(float dt, vec3 gravity) {
    const int nx = d_.nx, nz = d_.nz;
    const float cellArea = dx_ * dz_;
    const float hx = d_.sizeX * 0.5f, hz = d_.sizeZ * 0.5f;
    auto cellVel = [&](int i, int j) {
        return vec3(0.5f * (U(i, j) + U(i + 1, j)), 0.0f, 0.5f * (W(i, j) + W(i, j + 1)));
    };
    // 1. Surface shooting up: wall slaps and colliding fronts throw droplets.
    // Judged on 4x4 blocks: a whole patch rising together is a real jet; a single cell
    // refilling a dent is not.
    for (int j = 0; j + 4 <= nz; j += 4)
        for (int i = 0; i + 4 <= nx; i += 4) {
            float rise = 0, depth = 0;
            for (int jj = 0; jj < 4; ++jj)
                for (int ii = 0; ii < 4; ++ii) { rise += dh_[size_t(j + jj) * nx + i + ii]; depth += H(i + ii, j + jj); }
            rise *= 1.0f / 16.0f;
            depth *= 1.0f / 16.0f;
            if (rise < 0.32f || depth < 0.006f) continue;
            float p = (rise - 0.32f) * 40.0f * dt;   // chance per block per step
            int count = int(p) + (rng_.uniform() < p - float(int(p)) ? 1 : 0);
            for (int k = 0; k < std::min(count, 3); ++k) {
                int ci = i + int(rng_.uniform() * 3.99f), cj = j + int(rng_.uniform() * 3.99f);
                float r = rng_.range(0.0012f, 0.0036f);
                vec3 v = cellVel(ci, cj) * 0.6f + vec3(rng_.range(-0.3f, 0.3f), rise * rng_.range(1.6f, 3.0f) + 0.35f, rng_.range(-0.3f, 0.3f));
                emit(ci, cj, 4.18879f * r * r * r, v);
            }
        }
    // 2. Effective gravity pointing up, away from the bottom: the water lifts off.
    float up = gravity.y;  // > 0: "gravity" pulls towards the open top
    if (up > 0.8f) {
        // fraction of the water that detaches during this step
        float frac = clampf(up * dt * 0.9f, 0.0f, 0.5f);
        int tries = int(frac * float(nx * nz) / 9.0f) + 1;
        for (int k = 0; k < tries && drops_.size() < kMaxDroplets; ++k) {
            int i = int(rng_.uniform() * float(nx)) % nx, j = int(rng_.uniform() * float(nz)) % nz;
            if (H(i, j) < 0.002f) continue;
            float r = rng_.range(0.003f, 0.0075f);   // blobs rather than mist: the bulk goes up
            vec3 v = cellVel(i, j) + vec3(rng_.range(-0.15f, 0.15f), rng_.range(0.0f, 0.25f), rng_.range(-0.15f, 0.15f));
            emit(i, j, 4.18879f * r * r * r, v);
        }
    }
    // 3. Fly, bounce off the glass, land.
    const float drag = 0.6f;
    size_t w = 0;
    for (size_t k = 0; k < drops_.size(); ++k) {
        Droplet d = drops_[k];
        d.v += (gravity - d.v * drag) * dt;
        d.p += d.v * dt;
        // walls (the glass is taken to continue upwards: nothing is spilled)
        if (d.p.x < -hx + d.r) { d.p.x = -hx + d.r; d.v.x = std::fabs(d.v.x) * 0.35f; }
        if (d.p.x > hx - d.r) { d.p.x = hx - d.r; d.v.x = -std::fabs(d.v.x) * 0.35f; }
        if (d.p.z < -hz + d.r) { d.p.z = -hz + d.r; d.v.z = std::fabs(d.v.z) * 0.35f; }
        if (d.p.z > hz - d.r) { d.p.z = hz - d.r; d.v.z = -std::fabs(d.v.z) * 0.35f; }
        // a lid a little above the rim (the phone's screen in tray mode)
        float lid = d_.wallHeight * 2.4f;
        if (d.p.y > lid - d.r) { d.p.y = lid - d.r; d.v.y = -std::fabs(d.v.y) * 0.25f; d.v.x *= 0.7f; d.v.z *= 0.7f; }
        int i = std::clamp(int((d.p.x + hx) / dx_), 0, nx - 1), j = std::clamp(int((d.p.z + hz) / dz_), 0, nz - 1);
        float surf = H(i, j);
        d.life += dt;
        bool land = d.p.y - d.r * 0.5f <= surf && (d.v.y <= 0 || d.life > 0.05f) && up <= 0.8f;
        if (d.p.y < d.r) { d.p.y = d.r; if (up <= 0.8f) land = true; else d.v.y = std::fabs(d.v.y) * 0.2f; }
        if (land || d.life > 12.0f) {
            float vol = 4.18879f * d.r * d.r * d.r;
            // spread over a small disc; the impact dents the surface and rings out
            int rad = std::clamp(int(d.r * 1.5f / dx_), 1, 4);
            int cnt = 0;
            for (int jj = j - rad; jj <= j + rad; ++jj)
                for (int ii = i - rad; ii <= i + rad; ++ii)
                    if (ii >= 0 && jj >= 0 && ii < nx && jj < nz) ++cnt;
            for (int jj = j - rad; jj <= j + rad; ++jj)
                for (int ii = i - rad; ii <= i + rad; ++ii)
                    if (ii >= 0 && jj >= 0 && ii < nx && jj < nz) {
                        H(ii, jj) += vol / (cellArea * float(cnt));
                        rv_[size_t(jj) * nx + ii] += clampf(d.v.y, -3.0f, 0.0f) * 0.05f * (d.r / 0.003f);
                    }
            continue;
        }
        drops_[w++] = d;
    }
    drops_.resize(w);
}

void WaterTank::publish() {
    for (size_t k = 0; k < h_.size(); ++k) {
        float fade = clampf(h_[k] * 250.0f, 0.0f, 1.0f);  // no ripples on a film of water
        shown_[k] = clampf(h_[k] + r_[k] * fade, 0.0f, d_.wallHeight);
    }
}

void WaterTank::profileX(std::vector<float>& maxOut, std::vector<float>& meanOut) const {
    maxOut.assign(size_t(d_.nx), 0.0f);
    meanOut.assign(size_t(d_.nx), 0.0f);
    for (int j = 0; j < d_.nz; ++j)
        for (int i = 0; i < d_.nx; ++i) {
            float v = shown_[size_t(j) * d_.nx + i];
            maxOut[size_t(i)] = std::max(maxOut[size_t(i)], v);
            meanOut[size_t(i)] += v / float(d_.nz);
        }
}

}  // namespace d3::phys
