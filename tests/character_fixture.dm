// SPDX-License-Identifier: AGPL-3.0-only
// Compile-only local fixture. It has no hub, login requirement, network requests
// or external files beyond the pinned visible DMI. Do NOT host publicly.
world
    name = "PrimEra Character 3D Private QA"
    fps = 20
    view = 7
    maxx = 18
    maxy = 18
    maxz = 1
    mob = /mob/humanoid
    turf = /turf/floor
    hub = ""

/world/New()
    ..()
    var/mob/humanoid/subject = new(locate(9,11,1))
    subject.name = "Equipped"
    subject.outfit = 2
    subject.rebuild(SOUTH)
    var/mob/humanoid/bare = new(locate(8,11,1))
    bare.name = "Bare"
    bare.outfit = 0
    bare.rebuild(SOUTH)
    var/mob/humanoid/lying = new(locate(10,11,1))
    lying.name = "Prone"
    lying.outfit = 1
    lying.rebuild(WEST)
    lying.transform = matrix(90, MATRIX_ROTATE)
    var/mob/humanoid/ghost = new(locate(7,11,1))
    ghost.name = "Translucent"
    ghost.outfit = 2
    ghost.rebuild(EAST)
    ghost.alpha = 64
    var/mob/humanoid/other = new(locate(11,11,1))
    other.name = "Unrecognized"
    other.outfit = 1
    other.rebuild(NORTH)
    other.overlays += image('floors.dmi', icon_state = "checker")
    new /turf/wall(locate(11,10,1))
    // Isolated L-corner for local movement/camera tests. The original
    // mannequin lineup, spawn and its comparison wall stay in place.
    new /turf/wall(locate(4,6,1))
    new /turf/wall(locate(5,6,1))
    new /turf/wall(locate(5,5,1))
    world.log << "Fixture initialized"

/world/IsBanned(key,address,computer_id,type)
    // Belt-and-suspenders, NOT permission to start a public listener.
    if(address && address != "127.0.0.1" && address != "::1")
        return list("reason" = "Offline QA only", "desc" = "Local connections only")
    return ..()

// An explicit server-side acknowledgement separates an actual turf click
// from dropped input or a click on the local mob. Only this QA world logs it.
/turf/Click()
    var/target = "QA turf: [type] ([x],[y],[z])"
    world.log << target
    if(usr)
        usr << target

/turf/floor
    icon = 'floors.dmi'
    icon_state = "floor"
    plane = -6
/turf/wall
    icon = 'walls.dmi'
    icon_state = "riveted"
    plane = -5
    density = TRUE
    opacity = TRUE

/mob/humanoid
    plane = -4
    icon = 'bodyparts.dmi'
    icon_state = ""
    layer = 4
    density = TRUE
    var/outfit = 1
    var/show_hair = TRUE
    var/skin_colour = "#d2a27f"
    var/hair_colour = "#633b32"
    New()
        ..()
        rebuild(SOUTH)

    Login()
        ..()
        loc = locate(9,8,1)
        name = "Local QA"
        rebuild(NORTH)
        src << "QA verbs: Rotate, Cycle Clothing, Toggle Hair. Click target to check server received it."
        world.log << "Local fixture Login"

    Click()
        world.log << "QA click: [name]"
        usr << "Selected [name]"

    verb/Rotate()
        var/mob/humanoid/subject
        for(var/mob/humanoid/m in world)
            if(m.name == "Equipped")
                subject = m
                break
        if(subject)
            subject.rebuild(turn(subject.dir,90))
            world.log << "QA subject facing: [subject.dir]"

    verb/Cycle_Clothing()
        for(var/mob/humanoid/m in world)
            if(m.name == "Equipped" || m == src)
                m.outfit = (m.outfit + 1) % 3
                m.rebuild(m.dir)
                world.log << "QA outfit [m.name]: [m.outfit]"

    verb/Toggle_Hair()
        for(var/mob/humanoid/m in world)
            if(m.name == "Equipped" || m == src)
                m.show_hair = !m.show_hair
                m.rebuild(m.dir)

    proc/rebuild(facing)
        dir = facing
        overlays = null
        var/list/o = list()
        for(var/state in list("human_l_leg","human_r_leg","human_chest_m","human_l_arm","human_r_arm","human_l_hand","human_r_hand","human_head_m"))
            var/image/part = image('bodyparts.dmi', icon_state = state, dir=facing)
            part.color = skin_colour
            o += part
        var/image/eye = image('eyes.dmi', icon_state="eyes_l", dir=facing)
        eye.color = "#419bca"
        o += eye
        var/image/beard = image('face.dmi', icon_state="facial_fullbeard", dir=facing)
        beard.color=hair_colour
        o += beard
        if(show_hair)
            var/image/hair = image('hair.dmi', icon_state="hair_rockstar", dir=facing)
            hair.color=hair_colour
            o += hair
        if(outfit >= 1)
            o += image('uniform.dmi', icon_state="captain", dir=facing)
            o += image('feet.dmi', icon_state="jackboots", dir=facing)
        if(outfit >= 2)
            o += image('coat.dmi', icon_state="labcoat", dir=facing)
            o += image('hands.dmi', icon_state="yellow", dir=facing)
            o += image('hats.dmi', icon_state="tophat", dir=facing)
        overlays = o
