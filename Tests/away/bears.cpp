// The ground the bears live on, how far the spray reaches and how a bear stands. What they do is tested in Tests/sim/bears.c.
#include "Core/Pass.h"
#include "check.h"

#include <algorithm>
#include <cmath>

using namespace Away;

namespace
{
	Mountain where;
}

int main(int argc, char** argv)
{
	const std::string root = argc > 1 ? argv[1] : ".";
	CHECK(where.Load(Json::parse(readFile(root + "/Data/world/roads.json")), Json::parse(readFile(root + "/Data/away/mountain.json")), readFile(root + "/Data/away/mountain-heights.bin")), "mountain data");
	CHECK(where.Height(-1690, -1839) > 200, "summit at %.1f m", where.Height(-1690, -1839));
	for (double s = 100; s < where.length; s += 137)
	{
		const Spot p = where.Nearest(where.On(s, 3));
		CHECK(std::fabs(p.distance - 3) < 0.4, "road at %.0f: %.2f m off", s, p.distance);
	}
	for (const Mountain::Den& D : where.dens)
	{
		CHECK(where.Water(D.at.x, D.at.z) < -1, "den %d is wet", D.id);
		CHECK(!where.InHaven(D.at), "den %d is in a yard", D.id);
	}
	{
		const Terrace* gate = where.Find("gate");
		CHECK(gate && where.InHaven({gate->x, gate->z}), "the yard at the gate is no haven");
		CHECK(!where.InHaven(where.On(2500, 9)), "the verge is a haven");
		CHECK(where.InTunnel(where.On((where.tunnelStart + where.tunnelEnd) / 2)) && !where.InTunnel(where.On(2500)), "the tunnel is somewhere else");
	}
	{
		const Point me = where.On(2500, 9);
		CHECK(Spray::Catches(me, 0, 0.3, {me.x, me.z - 4}), "missed at four metres");
		CHECK(!Spray::Catches(me, M_PI, 0.3, {me.x, me.z - 4}), "sprayed behind his back");
		CHECK(!Spray::Catches(me, 0, 0.3, {me.x, me.z - 9}), "reached nine metres");
	}
	{
		// The skeleton keeps its feet on the ground and its joints finite.
		Skeleton s;
		for (int i = 0; i < 600; i++)
		{
			Stance how;
			how.speed = i / 80.;
			how.rear = i % 200 > 150;
			how.punch = i % 97 / 97.;
			how.roar = i % 50 > 25;
			s.Pose(i / 60., 1 / 60., how, 3);
			for (const Bone& B : s.bones) CHECK(std::isfinite(B.rx + B.ry + B.rz + B.x + B.y + B.z) && std::fabs(B.rx) < 4, "joint at %.2f", B.rx);
		}
	}
	std::printf("bears: %s\n", failures ? "FAILED" : "ok");
	return failures ? 1 : 0;
}
