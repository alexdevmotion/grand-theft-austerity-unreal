#pragma once

#include "Traffic.h"

namespace Streets
{
	enum class District : uint8_t { City, Period, Outer, Mountain };

	/** Data/streets/traffic.json: sizes and how common each registration is. */
	inline std::vector<Shape> readFleet(const Json& data, District district)
	{
		std::vector<Shape> out;
		for (const Json& entry : data["shapes"].items)
		{
			Shape s;
			s.style = entry["style"].integer();
			s.kind = entry["kind"].text == "truck" ? Kind::Truck : entry["kind"].text == "bus" ? Kind::Bus : Kind::Car;
			const Json& size = entry["size"];
			s.width = size.at(0).num();
			s.length = size.at(1).num();
			s.height = size.at(2).num();
			s.base = entry["base"].num();
			s.pull = entry["pull"].num(2);
			s.top = entry["top"].num(30);
			s.weight = entry["weights"].at(static_cast<size_t>(district)).num();
			if (s.weight > 0) out.push_back(s);
		}
		return out;
	}
}
