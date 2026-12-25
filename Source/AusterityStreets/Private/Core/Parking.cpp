#include "Parking.h"

namespace Streets
{
	namespace
	{
		/** Every object with a place on the map, however deep. */
		template <typename F> void places(const Json& data, F&& visit)
		{
			if (data["x"] && data["z"]) visit(data);
			for (const auto& f : data.fields) places(f.second, visit);
			for (const Json& i : data.items) places(i, visit);
		}
	}

	void Parking::mind(const Json& anchors, const Json& transit, const Json& landmarks, const Json& props, const Json& lamps)
	{
		const auto clear = [&](const Json& data, double radius)
		{
			places(data, [&](const Json& p) { clearings.push_back({ StreetMap::fromRef(p["x"].num(), 0, p["z"].num()), radius }); });
		};
		clear(anchors, 8);
		clear(transit["buses"], 15);
		clear(landmarks, 8);
		for (const Json& p : props["props"].items)
			for (const Json& b : p["boxes"].items)
				if (b.size() > 5 && b.at(1).num() < 1.4) posts.push_back({ StreetMap::fromRef(b.at(0).num(), 0, b.at(2).num()), std::max(b.at(3).num(), b.at(5).num()) * 0.5 });
		for (const Json& l : lamps["lamps"].items) posts.push_back({ StreetMap::fromRef(l["x"].num(), 0, l["z"].num()), 0.2 });
	}

	void Parking::lay(const StreetMap& map, const Walls& walls, const std::vector<Shape>& fleet, uint32_t seed)
	{
		cars.clear();
		cells.clear();
		double total = 0;
		for (const Shape& s : fleet) total += s.kind == Kind::Car ? s.weight : 0;
		if (total <= 0) return;
		std::unordered_map<int64_t, std::vector<Spot>> standing;
		for (const Spot& p : posts) standing[key(p.at.x, p.at.y)].push_back(p);
		const auto blocked = [&](const Box& box)
		{
			for (const Spot& c : clearings) if (dist2(c.at, box.at) < c.radius * c.radius) return true;
			for (int x = -1; x <= 1; x++)
				for (int y = -1; y <= 1; y++)
				{
					const auto found = standing.find(key(box.at.x + x * Cell, box.at.y + y * Cell));
					if (found == standing.end()) continue;
					for (const Spot& p : found->second)
					{
						const Vec d = p.at - box.at;
						if (std::fabs(dot(d, heading(box.yaw))) < box.length * 0.5 + 0.2 + p.radius && std::fabs(dot(d, rightOf(box.yaw))) < box.width * 0.5 + 0.12 + p.radius) return true;
					}
				}
			return walls.hits(box, 0.2);
		};
		for (size_t e = 0; e < map.edges.size(); e++)
		{
			const Edge& edge = map.edges[e];
			const std::string& name = map.classes[edge.cls].name;
			const double busy = name == "street" || name == "tramway" ? 0.5 : name == "service" ? 0.55 : name == "avenue" ? 0.4 : name == "seaside" ? 0.6 : 0;
			if (busy <= 0) continue;
			// How far out the last lane of traffic reaches.
			double lane = 0;
			for (const Link& l : map.links) if (l.edge == static_cast<int>(e) && !l.turn && !l.tram) lane = std::max(lane, std::fabs(l.offset));
			for (const int side : { -1, 1 })
			{
				Random random;
				random.state = seed * 7919u + static_cast<uint32_t>(e) * 104729u + (side > 0 ? 1u : 0u);
				for (int i = 0; i < 4; i++) random.next();
				double s = 19 + random.range(0, 12);
				while (s < edge.curve.length - 19)
				{
					// A few cars nose to tail, then a gap.
					const int row = 1 + static_cast<int>(random.next() * 4.5);
					for (int k = 0; k < row && s < edge.curve.length - 19; k++)
					{
						double pick = random.next() * total;
						const Shape* shape = nullptr;
						for (const Shape& f : fleet)
						{
							if (f.kind != Kind::Car) continue;
							shape = &f;
							if ((pick -= f.weight) <= 0) break;
						}
						const uint32_t paint = static_cast<uint32_t>(random.next() * 1e6);
						const double untidy = random.range(-0.09, 0.12), crooked = random.range(-0.025, 0.025), against = random.next();
						const bool taken = random.next() < busy;
						s += shape->length * 0.5;
						const Pose on = edge.curve.sample(s);
						s += shape->length * 0.5 + random.range(0.7, 1.5);
						if (!taken) continue;
						const double half = shape->width * 0.5;
						const double across = std::max(edge.half - half - 0.12, lane + 0.95 + 0.42 + half) + untidy;
						Parked car;
						car.pose.at = local(on, 0, side * across);
						car.pose.at.z = on.at.z;
						// Now and then somebody parks facing the traffic.
						car.pose.yaw = wrap(on.yaw + (side > 0 ? 0 : Pi) + (against < 0.12 ? Pi : 0) + crooked);
						// The kerb is 12 cm high and one pair of wheels stands on it.
						const double over = across + half - 0.1 - edge.half;
						if (over > 0)
						{
							car.lean = std::atan(0.12 / (shape->width - 0.2)) * (against < 0.12 ? 1 : -1);
							car.pose.at.z += 0.06;
						}
						car.shape = *shape;
						car.paint = paint;
						if (blocked({ car.pose.at, car.pose.yaw, shape->length, shape->width })) continue;
						add(car);
					}
					s += random.range(9, 34);
				}
			}
		}
	}

	int Parking::add(const Parked& car)
	{
		const int index = static_cast<int>(cars.size());
		cells[key(car.pose.at.x, car.pose.at.y)].push_back(index);
		cars.push_back(car);
		return index;
	}

	void Parking::near(const Vec& p, double range, std::vector<int>& out) const
	{
		out.clear();
		const int reach = static_cast<int>(std::ceil(range / Cell));
		for (int x = -reach; x <= reach; x++)
			for (int y = -reach; y <= reach; y++)
			{
				const auto found = cells.find(key(p.x + x * Cell, p.y + y * Cell));
				if (found == cells.end()) continue;
				for (const int i : found->second)
					if (!cars[i].gone && dist2(cars[i].pose.at, p) < range * range) out.push_back(i);
			}
	}
}
