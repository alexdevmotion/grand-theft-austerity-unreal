#pragma once

#include "Geometry.h"
#include "Json.h"

#include <unordered_map>

namespace Streets
{
	/** The city's solid boxes from Data/world/collision.json. Patrols look and drive past the same walls the player hits. */
	class Walls
	{
	public:
		struct Block
		{
			Box box;
			double top = 0;
		};
		std::vector<Block> blocks;

		void load(const Json& collision);

		/** Nothing taller than `eye` stands between two points. */
		bool clear(const Vec& a, const Vec& b, double eye = 1.35) const;
		/** A body `half` metres wide to each side can go straight from one to the other. */
		bool way(const Vec& a, const Vec& b, double half) const;
		bool hits(const Box& box, double margin = 0) const;
		/** Roof height at a spot, 0 in the open. */
		double roof(const Vec& p, double margin) const;
		/** Push a round body out of the walls. */
		Vec slide(Vec p, double radius) const;

	private:
		static constexpr double Cell = 24;
		std::unordered_map<int64_t, std::vector<int>> cells;
		static int64_t key(int x, int y) { return (static_cast<int64_t>(x) << 32) ^ static_cast<uint32_t>(y); }
		bool crosses(const Vec& a, const Vec& b, double half, double eye) const;
		template <typename F> void near(const Vec& lo, const Vec& hi, F&& visit) const;
		mutable std::vector<uint32_t> seen;
		mutable uint32_t stamp = 0;
	};
}
