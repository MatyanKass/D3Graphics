#include "d3/physics/water.h"

#include <algorithm>
#include <cmath>

namespace d3::phys {

namespace {
constexpr float kDry = 1e-5f;        // m: thinner than this is a dry bottom
constexpr float kRippleSpeed = 0.26f; // m/s: capillary-gravity waves of 1-3 cm travel at ~0.23-0.3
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
}

void WaterTank::reset() { init(d_); }

float WaterTank::volume() const {
    double s = 0;
    for (float v : h_) s += v;
    return float(s * dx_ * dz_);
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

void WaterTank::substep(float dt, float g, float ax, float az, float yawRate, float yawAccel) {
    const int nx = d_.nx, nz = d_.nz;
    const float hx = d_.sizeX * 0.5f, hz = d_.sizeZ * 0.5f;
    const float w2 = yawRate * yawRate;
    // ---- momentum: pressure gradient + body force + advection + friction ----
    for (int j = 0; j < nz; ++j)
        for (int i = 1; i < nx; ++i) {
            float hl = H(i - 1, j), hr = H(i, j);
            float& u = U(i, j);
            if (hl <= kDry && hr <= kDry) { un_[size_t(j) * (nx + 1) + i] = 0; continue; }
            float x = i * dx_ - hx, z = (j + 0.5f) * dz_ - hz;
            // rotating frame about +Y: centrifugal + Euler (Coriolis is tiny at these speeds, kept anyway)
            float wc = 0.25f * (W(i - 1, j) + W(i, j) + W(i - 1, j + 1) + W(i, j + 1));
            float body = ax + w2 * x - yawAccel * z + 2.0f * yawRate * wc;
            // upwind advection u du/dx + w du/dz
            float dudx = u > 0 ? (u - U(i - 1, j)) / dx_ : (U(i + 1, j) - u) / dx_;
            float dudz = 0;
            if (wc > 0) { if (j > 0) dudz = (u - U(i, j - 1)) / dz_; }
            else if (j < nz - 1) dudz = (U(i, j + 1) - u) / dz_;
            float hm = std::max(0.5f * (hl + hr), 1e-3f);
            float fr = 0.25f + 6e-6f / (hm * hm) + 2.5f * std::fabs(u) / hm * 0.01f;  // viscous bottom + turbulent drag
            float v = u + dt * (-g * (hr - hl) / dx_ + body - u * dudx - wc * dudz);
            // a wet cell cannot push water uphill onto a dry, higher neighbour's side of nothing
            if (hl <= kDry && v < 0) v = 0;
            if (hr <= kDry && v > 0) v = 0;
            un_[size_t(j) * (nx + 1) + i] = v / (1.0f + dt * fr);
        }
    for (int j = 1; j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            float hl = H(i, j - 1), hr = H(i, j);
            float& w = W(i, j);
            if (hl <= kDry && hr <= kDry) { wn_[size_t(j) * nx + i] = 0; continue; }
            float x = (i + 0.5f) * dx_ - hx, z = j * dz_ - hz;
            float uc = 0.25f * (U(i, j - 1) + U(i + 1, j - 1) + U(i, j) + U(i + 1, j));
            float body = az + w2 * z + yawAccel * x - 2.0f * yawRate * uc;
            float dwdz = w > 0 ? (w - W(i, j - 1)) / dz_ : (W(i, j + 1) - w) / dz_;
            float dwdx = 0;
            if (uc > 0) { if (i > 0) dwdx = (w - W(i - 1, j)) / dx_; }
            else if (i < nx - 1) dwdx = (W(i + 1, j) - w) / dx_;
            float hm = std::max(0.5f * (hl + hr), 1e-3f);
            float fr = 0.25f + 6e-6f / (hm * hm) + 2.5f * std::fabs(w) / hm * 0.01f;
            float v = w + dt * (-g * (hr - hl) / dz_ + body - w * dwdz - uc * dwdx);
            if (hl <= kDry && v < 0) v = 0;
            if (hr <= kDry && v > 0) v = 0;
            wn_[size_t(j) * nx + i] = v / (1.0f + dt * fr);
        }
    // speed limit keeps the explicit scheme inside its CFL bound whatever the input
    const float vmax = 0.45f * std::min(dx_, dz_) / dt;
    float ms = 0;
    for (int j = 0; j < nz; ++j)
        for (int i = 1; i < nx; ++i) {
            float v = clampf(un_[size_t(j) * (nx + 1) + i], -vmax, vmax);
            U(i, j) = v;
            ms = std::max(ms, std::fabs(v));
        }
    for (int j = 1; j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            float v = clampf(wn_[size_t(j) * nx + i], -vmax, vmax);
            W(i, j) = v;
            ms = std::max(ms, std::fabs(v));
        }
    maxSpeed_ = ms;
    // ---- continuity: upwind fluxes, limited so no cell gives away more than it holds ----
    for (int j = 0; j < nz; ++j) {
        fx_[size_t(j) * (nx + 1)] = fx_[size_t(j) * (nx + 1) + nx] = 0;
        for (int i = 1; i < nx; ++i) {
            float u = U(i, j);
            fx_[size_t(j) * (nx + 1) + i] = u * (u > 0 ? H(i - 1, j) : H(i, j)) * dz_;  // m^3/s
        }
    }
    for (int i = 0; i < nx; ++i) {
        fz_[i] = fz_[size_t(nz) * nx + i] = 0;
        for (int j = 1; j < nz; ++j) {
            float w = W(i, j);
            fz_[size_t(j) * nx + i] = w * (w > 0 ? H(i, j - 1) : H(i, j)) * dx_;
        }
    }
    const float cellArea = dx_ * dz_;
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            float& fl = fx_[size_t(j) * (nx + 1) + i];
            float& frr = fx_[size_t(j) * (nx + 1) + i + 1];
            float& fb = fz_[size_t(j) * nx + i];
            float& ft = fz_[size_t(j + 1) * nx + i];
            float out = std::max(0.0f, -fl) + std::max(0.0f, frr) + std::max(0.0f, -fb) + std::max(0.0f, ft);
            float have = H(i, j) * cellArea / dt;
            if (out > have && out > 0) {
                float k = have / out;
                if (fl < 0) fl *= k;
                if (frr > 0) frr *= k;
                if (fb < 0) fb *= k;
                if (ft > 0) ft *= k;
            }
        }
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            float div = fx_[size_t(j) * (nx + 1) + i + 1] - fx_[size_t(j) * (nx + 1) + i] + fz_[size_t(j + 1) * nx + i] -
                        fz_[size_t(j) * nx + i];
            float rate = -div / cellArea;
            dh_[size_t(j) * nx + i] = rate;
            H(i, j) = std::max(0.0f, H(i, j) + dt * rate);
        }
}

void WaterTank::rippleStep(float dt, float jolt) {
    const int nx = d_.nx, nz = d_.nz;
    const float c2 = kRippleSpeed * kRippleSpeed;
    auto R = [&](int i, int j) { return r_[size_t(clampf(float(j), 0, float(nz - 1))) * nx + size_t(clampf(float(i), 0, float(nx - 1)))]; };
    auto DH = [&](int i, int j) { return dh_[size_t(std::clamp(j, 0, nz - 1)) * nx + size_t(std::clamp(i, 0, nx - 1))]; };
    for (int j = 0; j < nz; ++j)
        for (int i = 0; i < nx; ++i) {
            float c = r_[size_t(j) * nx + i];
            float lap = (R(i - 1, j) + R(i + 1, j) - 2 * c) / (dx_ * dx_) + (R(i, j - 1) + R(i, j + 1) - 2 * c) / (dz_ * dz_);
            // source: the part of dh/dt its neighbourhood does not share (steep fronts, wall slaps)
            float src = DH(i, j) - 0.25f * (DH(i - 2, j) + DH(i + 2, j) + DH(i, j - 2) + DH(i, j + 2));
            float kick = jolt > 0 ? jolt * (rng_.uniform() - 0.5f) : 0.0f;
            float& v = rv_[size_t(j) * nx + i];
            v += dt * (c2 * lap + 1.2f * src - 60.0f * c) + kick;  // weak restoring term keeps the mean at zero
            v *= 1.0f / (1.0f + dt * 3.5f);
        }
    double mean = 0;
    for (size_t k = 0; k < r_.size(); ++k) {
        r_[k] = clampf(r_[k] + dt * rv_[k], -0.0015f, 0.0015f);
        if (h_[k] <= 4 * kDry) { r_[k] = 0; rv_[k] = 0; }
        mean += r_[k];
    }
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

    float hmax = 0;
    for (float h : h_) hmax = std::max(hmax, h);
    float c = std::sqrt(g * std::max(hmax, 1e-3f)) + maxSpeed_;
    float dtMax = 0.35f * std::min(dx_, dz_) / c;
    int n = std::clamp(int(std::ceil(dt / dtMax)), 1, 96);
    float sdt = dt / float(n);
    for (int k = 0; k < n; ++k) substep(sdt, g, ax, az, yawRate, yawAccel);

    // ripples: fixed small step for the faster of the two wave families
    float rdtMax = 0.4f * std::min(dx_, dz_) / kRippleSpeed;
    int rn = std::clamp(int(std::ceil(dt / rdtMax)), 1, 16);
    float jo = jolt > 1.5f ? std::min(jolt, 40.0f) * 1.2e-4f : 0.0f;  // a jolt roughens the whole surface
    for (int k = 0; k < rn; ++k) rippleStep(dt / float(rn), k == 0 ? jo : 0.0f);
    time_ += dt;
    publish();
}

void WaterTank::publish() {
    for (size_t k = 0; k < h_.size(); ++k) {
        float fade = clampf(h_[k] / 0.004f, 0.0f, 1.0f);  // no ripples on a film of water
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
