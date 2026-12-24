#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

/**
 * The street rules are plain C++ with no Unreal types, so Tests/streets can soak them for hours of game time in seconds.
 * Units are metres and radians in Unreal's axes: x north, y east, z up, yaw from x towards y (clockwise from above).
 */
namespace Streets
{
	constexpr double Pi = 3.14159265358979323846;
	constexpr double Far = 1e9;

	struct Vec
	{
		double x = 0, y = 0, z = 0;
		Vec operator+(const Vec& b) const { return { x + b.x, y + b.y, z + b.z }; }
		Vec operator-(const Vec& b) const { return { x - b.x, y - b.y, z - b.z }; }
		Vec operator*(double k) const { return { x * k, y * k, z * k }; }
	};

	struct Pose
	{
		Vec at;
		double yaw = 0;
	};

	inline double clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
	inline double mix(double a, double b, double t) { return a + (b - a) * t; }
	inline double sign(double v) { return v < 0 ? -1.0 : 1.0; }
	/** Over the ground. Height never matters for right of way. */
	inline double dist2(const Vec& a, const Vec& b) { return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y); }
	inline double dist(const Vec& a, const Vec& b) { return std::sqrt(dist2(a, b)); }
	inline double wrap(double a) { return std::remainder(a, 2 * Pi); }
	inline Vec heading(double yaw) { return { std::cos(yaw), std::sin(yaw), 0 }; }
	inline Vec rightOf(double yaw) { return { -std::sin(yaw), std::cos(yaw), 0 }; }
	inline double dot(const Vec& a, const Vec& b) { return a.x * b.x + a.y * b.y; }
	inline double bearing(const Vec& from, const Vec& to) { return std::atan2(to.y - from.y, to.x - from.x); }
	/** Point `along` metres ahead and `across` metres to the right. */
	inline Vec local(const Pose& p, double along, double across)
	{
		const double c = std::cos(p.yaw), s = std::sin(p.yaw);
		return { p.at.x + along * c - across * s, p.at.y + along * s + across * c, p.at.z };
	}

	/** Box on the ground. A person is a small one. */
	struct Box
	{
		Vec at;
		double yaw = 0, length = 0, width = 0;
	};

	inline bool overlap(const Box& a, const Box& b, double margin = 0)
	{
		const double reach = (a.length + a.width + b.length + b.width) * 0.5 + margin;
		if (dist2(a.at, b.at) > reach * reach) return false;
		const Vec axes[4] = { heading(a.yaw), rightOf(a.yaw), heading(b.yaw), rightOf(b.yaw) };
		const Vec d = b.at - a.at;
		for (const Vec& n : axes)
		{
			const double ra = std::fabs(dot(axes[0], n)) * a.length * 0.5 + std::fabs(dot(axes[1], n)) * a.width * 0.5;
			const double rb = std::fabs(dot(axes[2], n)) * b.length * 0.5 + std::fabs(dot(axes[3], n)) * b.width * 0.5;
			if (std::fabs(dot(d, n)) > ra + rb + margin) return false;
		}
		return true;
	}

	struct Random
	{
		uint32_t state = 0x794c9121u;
		double next()
		{
			state = state * 1664525u + 1013904223u;
			return state / 4294967296.0;
		}
		double range(double lo, double hi) { return lo + (hi - lo) * next(); }
		int index(int count) { return std::min(count - 1, static_cast<int>(next() * count)); }
	};

	/** A curve with its running length. */
	struct Curve
	{
		std::vector<Vec> pts;
		std::vector<double> at;
		double length = 0;

		void build(std::vector<Vec> points)
		{
			pts = std::move(points);
			at.assign(pts.size(), 0);
			for (size_t i = 1; i < pts.size(); i++) at[i] = at[i - 1] + dist(pts[i - 1], pts[i]);
			length = at.empty() ? 0 : at.back();
		}

		size_t segment(double s) const
		{
			size_t lo = 0, hi = pts.size() - 1;
			while (hi - lo > 1)
			{
				const size_t mid = (lo + hi) / 2;
				if (at[mid] <= s) lo = mid;
				else hi = mid;
			}
			return lo;
		}

		/** Runs on straight past either end. */
		Pose sample(double s) const
		{
			const size_t i = segment(s);
			const Vec d = pts[i + 1] - pts[i];
			const double len = std::max(1e-6, at[i + 1] - at[i]);
			const double t = (s - at[i]) / len;
			Vec p = pts[i] + d * t;
			p.z = pts[i].z + d.z * clamp(t, 0, 1);
			return { p, std::atan2(d.y, d.x) };
		}

		/** Nearest distance along the curve, searching between two distances. `side` is metres to the right of it. */
		double project(const Vec& p, double from, double to, double* side = nullptr) const
		{
			double best = Far, result = clamp(from, 0, length), across = 0;
			for (size_t i = 0; i + 1 < pts.size(); i++)
			{
				if (at[i + 1] < from || at[i] > to) continue;
				const Vec d = pts[i + 1] - pts[i];
				const double len2 = std::max(1e-9, d.x * d.x + d.y * d.y);
				double t = ((p.x - pts[i].x) * d.x + (p.y - pts[i].y) * d.y) / len2;
				// The first and last segments continue, so a car just past the end has a distance too.
				if (i > 0 || t > 0) t = std::max(0.0, t);
				if (i + 2 < pts.size() || t < 1) t = std::min(1.0, t);
				const Vec q = pts[i] + d * t;
				const double gap = dist2(p, q);
				if (gap >= best) continue;
				best = gap;
				result = at[i] + t * std::sqrt(len2);
				across = ((p.y - pts[i].y) * d.x - (p.x - pts[i].x) * d.y) / std::sqrt(len2);
			}
			if (side) *side = across;
			return result;
		}
	};
}
