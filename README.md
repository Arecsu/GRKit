This is for my beloved Ricoh GR IV.

I just wanted the damn Exposure Preview ON/OFF toggle. I don't know how Ricoh could have missed that one. It's incredibly important for flash photography.

So I set out to reverse-engineer the firmware and find a way to turn it off. I knew it could be done because I already had a workaround. I'd turn on Auto ISO and set the upper limit to the ISO I wanted to shoot at. Even when the camera hit that limit, the preview stayed bright enough for me to actually see what I was shooting.

Remember, this camera has NO viewfinder. All we have is the LCD, which by default shows you how the picture will look at your current settings. Pretty handy most of the time. Hell on earth if you need to use a flash.

Then I came across [GRMod](https://github.com/Maxwooow/Ricoh-GRMod). Turns out they'd already added the very toggle I was looking for. Super nice!! It works great. I love it <3

But... I also wanted to have some fun.

There's another project called [GRKit](https://github.com/ahonn/grkit). Instead of modifying the firmware, it loads stuff from the SD card. A little more limited, perhaps, but a safer way to tinker with the camera.

So, just to score a few ego points and have a laugh (I had plenty), I got [DOOM](extras/doom-classic/README.md) and [Pokémon Red](extras/gameboy/README.md) running on my GR IV straight from the SD card.

It's quite the icebreaker when I meet someone new. The camera catches people's attention all by itself. But the look on their faces when they see the Pokémon logo appear on the screen... priceless.

---

[How it works and how I built the card](docs/arcade.md). This experiment requires **one particular GRMod build for the GR IV, based on firmware 1.21**. It won't work on a stock camera. There's no firmware, Pokémon ROM or DOOM WAD in this repository.

[GRKit license](LICENSE) · [Upstream credits](resources/LICENSES.md) · [Game code and licenses](docs/arcade.md#what-stays-on-my-computer)
