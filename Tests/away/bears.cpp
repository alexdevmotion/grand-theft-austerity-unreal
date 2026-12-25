// The mountain is dangerous on foot, safe in the yards and in the tunnel, and a bow, a spray or a flare helps.
#include "Core/Pass.h"
#include "check.h"

#include <algorithm>
#include <cmath>
#include <map>

using namespace Away;

namespace
{
	Mountain where;

	struct Walk
	{
		Pack pack{where};
		Prey me;
		std::map<int, int> heard;
		double mauled = 0;
		void Run(double seconds, double speed = 0, double yaw = 0)
		{
			const double dt = 1 / 60.;
			for (double t = 0; t < seconds; t += dt)
			{
				me.at.x -= std::sin(yaw) * speed * dt;
				me.at.z -= std::cos(yaw) * speed * dt;
				pack.Step(dt, me);
				for (const Growl& G : pack.sounds)
				{
					heard[G.kind]++;
					if (G.kind == Growl::Maul) mauled += G.value;
				}
				pack.sounds.clear();
			}
		}
		int Nearest() const
		{
			int best = 0;
			double least = 1e9;
			for (const Bear& B : pack.bears)
				if (B.active && !B.Dead() && Range(B.at, me.at) < least) least = Range(B.at, me.at), best = B.slot;
			return best;
		}
	};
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
	const Point verge = where.On(2500, 9);
	{
		Walk w;
		w.me.at = verge;
		w.Run(3);
		CHECK(w.pack.Awake() > 10, "%d awake", w.pack.Awake());
		w.Run(25);
		CHECK(w.heard[Growl::Warned] == 1 && w.heard[Growl::Roar] > 0, "no warning");
		CHECK(w.mauled >= 48, "standing still cost only %.0f", w.mauled);
		CHECK(w.pack.Hunting() <= 7 + 1, "%d at once", w.pack.Hunting());
		w.pack.Rescue();
		const double before = w.mauled;
		w.me.excused = true;
		w.Run(6);
		CHECK(w.mauled == before, "mauled while being rescued");
	}
	{
		// The gate yard, and the tunnel.
		const Terrace* gate = where.Find("gate");
		Walk w;
		w.me.at = {gate->x, gate->z};
		w.Run(40);
		CHECK(w.mauled == 0 && w.pack.Hunting() == 0, "bears in the yard at the gate");
		Walk t;
		t.me.at = where.On((where.tunnelStart + where.tunnelEnd) / 2);
		t.Run(40);
		CHECK(t.mauled == 0, "bears in the tunnel");
		Walk r;
		r.me.at = verge;
		r.me.excused = true;
		r.Run(30);
		CHECK(r.mauled == 0 && r.pack.Hunting() == 0, "bears on a timed stage");
	}
	{
		// A quick car is gone before they are up. A parked one is a tin.
		Walk w;
		w.me.at = verge;
		w.me.driving = true;
		w.me.speed = 20;
		w.Run(8);
		CHECK(w.pack.Hunting() == 0, "chased a fast car");
		w.me.speed = 0;
		w.Run(25);
		CHECK(w.heard[Growl::Bodywork] > 0, "ignored a parked car");
	}
	{
		// One full draw drops a bear, a shot from the hip does too; the spray only buys time; a flare sends it home.
		Walk w;
		w.me.at = verge;
		w.Run(6);
		int b = w.Nearest();
		CHECK(w.pack.Hurt(b, 190, 0, 0, 1.2), "survived a full draw");
		CHECK(w.pack.bears[size_t(b)].Dead(), "not down");
		b = w.Nearest();
		w.pack.bears[size_t(b)].at = {w.me.at.x, w.me.at.z - 4};
		CHECK(Spray::Catches(w.me.at, 0, 0.3, w.pack.bears[size_t(b)].at), "missed at four metres");
		CHECK(!Spray::Catches(w.me.at, M_PI, 0.3, w.pack.bears[size_t(b)].at), "sprayed behind his back");
		CHECK(!Spray::Catches(w.me.at, 0, 0.3, {w.me.at.x, w.me.at.z - 9}), "reached nine metres");
		w.pack.Stun(b, Pack::StunTime);
		const Point held = w.pack.bears[size_t(b)].at;
		w.Run(1.2);
		CHECK(Range(held, w.pack.bears[size_t(b)].at) < 0.8, "a blinded bear walked %.2f m", Range(held, w.pack.bears[size_t(b)].at));
		w.pack.Scare(b);
		const double from = Range(w.pack.bears[size_t(b)].at, w.me.at);
		w.Run(4);
		CHECK(Range(w.pack.bears[size_t(b)].at, w.me.at) > from + 8, "a flare did not frighten it");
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
