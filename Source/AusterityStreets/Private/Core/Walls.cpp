#include "Walls.h"

namespace Streets
{
	void Walls::load(const Json& collision)
	{
		blocks.clear();
		cells.clear();
		for (const Json& b : collision["fixed"].items)
		{
			Block block;
			// Low kerbs and roofs overhead stop nobody.
			const double base = b.at(1).num(), high = b.at(4).num();
			if (base > 1.2 || base + high < 0.45) continue;
			block.box.at = { -b.at(2).num(), b.at(0).num(), base };
			block.box.yaw = -b.at(6).num();
			block.box.length = b.at(5).num();
			block.box.width = b.at(3).num();
			block.top = base + high;
			blocks.push_back(block);
		}
		for (size_t i = 0; i < blocks.size(); i++)
		{
			const Box& b = blocks[i].box;
			const double c = std::fabs(std::cos(b.yaw)), s = std::fabs(std::sin(b.yaw));
			const double rx = (b.length * c + b.width * s) * 0.5, ry = (b.length * s + b.width * c) * 0.5;
			for (int x = static_cast<int>(std::floor((b.at.x - rx) / Cell)); x <= static_cast<int>(std::floor((b.at.x + rx) / Cell)); x++)
				for (int y = static_cast<int>(std::floor((b.at.y - ry) / Cell)); y <= static_cast<int>(std::floor((b.at.y + ry) / Cell)); y++)
					cells[key(x, y)].push_back(static_cast<int>(i));
		}
		seen.assign(blocks.size(), 0);
	}

	template <typename F> void Walls::near(const Vec& lo, const Vec& hi, F&& visit) const
	{
		stamp++;
		for (int x = static_cast<int>(std::floor(lo.x / Cell)); x <= static_cast<int>(std::floor(hi.x / Cell)); x++)
			for (int y = static_cast<int>(std::floor(lo.y / Cell)); y <= static_cast<int>(std::floor(hi.y / Cell)); y++)
			{
				const auto found = cells.find(key(x, y));
				if (found == cells.end()) continue;
				for (const int i : found->second)
				{
					if (seen[i] == stamp) continue;
					seen[i] = stamp;
					if (visit(blocks[i])) return;
				}
			}
	}

	bool Walls::crosses(const Vec& a, const Vec& b, double half, double eye) const
	{
		// Walk the line in cell-sized pieces, so a long look does not visit a whole district.
		const double length = dist(a, b);
		const int steps = std::max(1, static_cast<int>(std::ceil(length / Cell)));
		for (int i = 0; i < steps; i++)
		{
			const Vec p = a + (b - a) * (static_cast<double>(i) / steps), q = a + (b - a) * (static_cast<double>(i + 1) / steps);
			bool hit = false;
			const Vec lo{ std::min(p.x, q.x) - half, std::min(p.y, q.y) - half }, hi{ std::max(p.x, q.x) + half, std::max(p.y, q.y) + half };
			near(lo, hi, [&](const Block& block)
			{
				if (block.top < eye) return false;
				const Vec n = heading(block.box.yaw), m = rightOf(block.box.yaw);
				const Vec from = p - block.box.at, step = q - p;
				double enter = 0, leave = 1;
				const double at[2] = { dot(from, n), dot(from, m) }, by[2] = { dot(step, n), dot(step, m) };
				const double reach[2] = { block.box.length * 0.5 + half, block.box.width * 0.5 + half };
				for (int k = 0; k < 2; k++)
				{
					if (std::fabs(by[k]) < 1e-9)
					{
						if (std::fabs(at[k]) > reach[k]) return false;
						continue;
					}
					double t0 = (-reach[k] - at[k]) / by[k], t1 = (reach[k] - at[k]) / by[k];
					if (t0 > t1) std::swap(t0, t1);
					enter = std::max(enter, t0);
					leave = std::min(leave, t1);
				}
				hit = enter <= leave;
				return hit;
			});
			if (hit) return true;
		}
		return false;
	}

	bool Walls::clear(const Vec& a, const Vec& b, double eye) const { return !crosses(a, b, 0, eye); }
	bool Walls::way(const Vec& a, const Vec& b, double half) const { return !crosses(a, b, half, 0.45); }

	bool Walls::hits(const Box& box, double margin) const
	{
		bool hit = false;
		const double r = (box.length + box.width) * 0.5 + margin;
		near({ box.at.x - r, box.at.y - r }, { box.at.x + r, box.at.y + r }, [&](const Block& block)
		{
			hit = overlap(box, block.box, margin);
			return hit;
		});
		return hit;
	}

	double Walls::roof(const Vec& p, double margin) const
	{
		double top = 0;
		near({ p.x - margin, p.y - margin }, { p.x + margin, p.y + margin }, [&](const Block& block)
		{
			const Vec d = p - block.box.at;
			if (std::fabs(dot(d, heading(block.box.yaw))) < block.box.length * 0.5 + margin && std::fabs(dot(d, rightOf(block.box.yaw))) < block.box.width * 0.5 + margin)
				top = std::max(top, block.top);
			return false;
		});
		return top;
	}

	Vec Walls::slide(Vec p, double radius) const
	{
		for (int round = 0; round < 3; round++)
		{
			bool moved = false;
			near({ p.x - radius, p.y - radius }, { p.x + radius, p.y + radius }, [&](const Block& block)
			{
				const Vec n = heading(block.box.yaw), m = rightOf(block.box.yaw), d = p - block.box.at;
				const double u = dot(d, n), v = dot(d, m), hu = block.box.length * 0.5, hv = block.box.width * 0.5;
				const double cu = clamp(u, -hu, hu), cv = clamp(v, -hv, hv);
				double du = u - cu, dv = v - cv;
				const double gap = std::sqrt(du * du + dv * dv);
				if (gap >= radius) return false;
				if (gap > 1e-6)
				{
					const double push = (radius - gap) / gap;
					p = p + n * (du * push) + m * (dv * push);
				}
				else if (hu - std::fabs(u) < hv - std::fabs(v)) p = p + n * (sign(u) * (hu - std::fabs(u) + radius));
				else p = p + m * (sign(v) * (hv - std::fabs(v) + radius));
				moved = true;
				return false;
			});
			if (!moved) break;
		}
		return p;
	}
}
