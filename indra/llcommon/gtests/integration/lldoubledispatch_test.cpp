/**
 * @file   lldoubledispatch_test.cpp
 * @author Nat Goodspeed
 * @date   2008-11-13
 * @brief  Test for lldoubledispatch.h
 *
 * This program tests the DoubleDispatch class, using a variation on the example
 * from Scott Meyers' "More Effective C++", Item 31.
 *
 * $LicenseInfo:firstyear=2008&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010, Linden Research, Inc.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 * Linden Research, Inc., 945 Battery Street, San Francisco, CA  94111  USA
 * $/LicenseInfo$
 */

// Precompiled header
#include "linden_common.h"
// associated header
#include "lldoubledispatch.h"
// STL headers
// std headers
#include <iostream>
#include <memory>
#include <string>
#include <typeinfo>
// external library headers
// other Linden headers
#include "support/llcommontest.h"


/*---------------------------- Class hierarchy -----------------------------*/
// All objects are GameObjects.
class GameObject
{
public:
    GameObject(const std::string& name): mName(name) {}
    virtual ~GameObject() {}
    virtual std::string stringize() { return std::string(typeid(*this).name()) + " " + mName; }

protected:
    std::string mName;
};

// SpaceStation, Asteroid and SpaceShip are peer GameObjects.
struct SpaceStation: public GameObject
{
    SpaceStation(const std::string& name): GameObject(name) {}
    // Only a dummy SpaceStation is constructed without a name
    SpaceStation(): GameObject("dummy") {}
};

struct Asteroid: public GameObject
{
    Asteroid(const std::string& name): GameObject(name) {}
    Asteroid(): GameObject("dummy") {}
};

struct SpaceShip: public GameObject
{
    SpaceShip(const std::string& name): GameObject(name) {}
    SpaceShip(): GameObject("dummy") {}
};

// SpaceShip is specialized further into CommercialShip and MilitaryShip.
struct CommercialShip: public SpaceShip
{
    CommercialShip(const std::string& name): SpaceShip(name) {}
    CommercialShip(): SpaceShip("dummy") {}
};

struct MilitaryShip: public SpaceShip
{
    MilitaryShip(const std::string& name): SpaceShip(name) {}
    MilitaryShip(): SpaceShip("dummy") {}
};

/*-------------------------- Collision functions ---------------------------*/
// This mechanism permits us to overcome a limitation of Meyers' approach:  we
// can declare the parameter types exactly as we want, rather than having to
// make them all GameObject& parameters.
std::string shipAsteroid(SpaceShip& ship, Asteroid& rock)
{
//  std::cout << rock.stringize() << " has pulverized " << ship.stringize() << std::endl;
    return "shipAsteroid";
}

std::string militaryShipAsteroid(MilitaryShip& ship, Asteroid& rock)
{
//  std::cout << rock.stringize() << " has severely damaged " << ship.stringize() << std::endl;
    return "militaryShipAsteroid";
}

std::string shipStation(SpaceShip& ship, SpaceStation& dock)
{
//  std::cout << ship.stringize() << " has docked at " << dock.stringize() << std::endl;
    return "shipStation";
}

std::string asteroidStation(Asteroid& rock, SpaceStation& dock)
{
//  std::cout << rock.stringize() << " has damaged " << dock.stringize() << std::endl;
    return "asteroidStation";
}

class LLDoubleDispatch_ : public ::testing::Test
{
protected:
    LLDoubleDispatch_():
        home(new SpaceStation("Terra Station")),
        obstacle(new Asteroid("Ganymede")),
        tug(new CommercialShip("Pilotfish")),
        patrol(new MilitaryShip("Enterprise"))
    {}

    // Instantiate and populate the DoubleDispatch object.
    typedef LLDoubleDispatch<std::string, GameObject> DD;
    DD dispatcher;

    // Instantiate a few GameObjects.  Make sure we refer to them
    // polymorphically, and don't let them leak.
    std::unique_ptr<GameObject> home;
    std::unique_ptr<GameObject> obstacle;
    std::unique_ptr<GameObject> tug;
    std::unique_ptr<GameObject> patrol;

    // prototype objects
    Asteroid dummyAsteroid;
    SpaceShip dummyShip;
    MilitaryShip dummyMilitary;
    CommercialShip dummyCommercial;
    SpaceStation dummyStation;
};

TEST_F(LLDoubleDispatch_, ExplicitTypesWrongOrder)
{
    // Describe param types using explicit DD::Type objects
    // (order-sensitive add() variant)
    dispatcher.add(DD::Type<SpaceShip>(), DD::Type<Asteroid>(), shipAsteroid, true);
    // naive adding, won't work
    dispatcher.add(DD::Type<MilitaryShip>(), DD::Type<Asteroid>(), militaryShipAsteroid, true);
    dispatcher.add(DD::Type<SpaceShip>(), DD::Type<SpaceStation>(), shipStation, true);
    dispatcher.add(DD::Type<Asteroid>(), DD::Type<SpaceStation>(), asteroidStation, true);

    // Try colliding them.
    EXPECT_EQ(dispatcher(*home, *tug),        // reverse params, SpaceShip subclass
              "shipStation");
    EXPECT_EQ(dispatcher(*patrol, *home),     // forward params, SpaceShip subclass
              "shipStation");
    EXPECT_EQ(dispatcher(*obstacle, *home),   // forward params
              "asteroidStation");
    EXPECT_EQ(dispatcher(*home, *obstacle),   // reverse params
              "asteroidStation");
    EXPECT_EQ(dispatcher(*tug, *obstacle),    // forward params, SpaceShip subclass
              "shipAsteroid");
    EXPECT_EQ(dispatcher(*obstacle, *patrol), // reverse params, SpaceShip subclass
              // won't use militaryShipAsteroid() because it was added
              // in wrong order
              "shipAsteroid");
}

TEST_F(LLDoubleDispatch_, ExplicitTypesCorrectOrder)
{
    // Describe param types using explicit DD::Type objects
    // (order-sensitive add() variant)
    // adding in correct order
    dispatcher.add(DD::Type<MilitaryShip>(), DD::Type<Asteroid>(), militaryShipAsteroid, true);
    dispatcher.add(DD::Type<SpaceShip>(), DD::Type<Asteroid>(), shipAsteroid, true);
    dispatcher.add(DD::Type<SpaceShip>(), DD::Type<SpaceStation>(), shipStation, true);
    dispatcher.add(DD::Type<Asteroid>(), DD::Type<SpaceStation>(), asteroidStation, true);

    EXPECT_EQ(dispatcher(*patrol, *obstacle), "militaryShipAsteroid");
    EXPECT_EQ(dispatcher(*tug, *obstacle), "shipAsteroid");
}

TEST_F(LLDoubleDispatch_, PrototypeInstances)
{
    // Describe param types with actual prototype instances
    // (order-insensitive add() variant)
    dispatcher.add(dummyMilitary, dummyAsteroid, militaryShipAsteroid);
    dispatcher.add(dummyShip, dummyAsteroid, shipAsteroid);
    dispatcher.add(dummyShip, dummyStation, shipStation);
    dispatcher.add(dummyAsteroid, dummyStation, asteroidStation);

    EXPECT_EQ(dispatcher(*patrol, *obstacle), "militaryShipAsteroid");
    EXPECT_EQ(dispatcher(*tug, *obstacle), "shipAsteroid");
    EXPECT_EQ(dispatcher(*obstacle, *patrol), "");
}

TEST_F(LLDoubleDispatch_, PrototypeInstancesWrongOrder)
{
    // Describe param types with actual prototype instances
    // (order-insensitive add() variant)
    dispatcher.add(dummyShip, dummyAsteroid, shipAsteroid);
    // Even if we add the militaryShipAsteroid in the wrong order, it
    // should still work.
    dispatcher.add(dummyMilitary, dummyAsteroid, militaryShipAsteroid);
    dispatcher.add(dummyShip, dummyStation, shipStation);
    dispatcher.add(dummyAsteroid, dummyStation, asteroidStation);

    EXPECT_EQ(dispatcher(*patrol, *obstacle), "militaryShipAsteroid");
    EXPECT_EQ(dispatcher(*tug, *obstacle), "shipAsteroid");
}

TEST_F(LLDoubleDispatch_, TemplateAdd)
{
    dispatcher.add<SpaceShip, Asteroid>(shipAsteroid);
    dispatcher.add<MilitaryShip, Asteroid>(militaryShipAsteroid);
    dispatcher.add<SpaceShip, SpaceStation>(shipStation);
    dispatcher.add<Asteroid, SpaceStation>(asteroidStation);

    EXPECT_EQ(dispatcher(*patrol, *obstacle), "militaryShipAsteroid");
    EXPECT_EQ(dispatcher(*tug, *obstacle), "shipAsteroid");
}
