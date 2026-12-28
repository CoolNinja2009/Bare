import bare

bare.window(1920, 1080, "My App")
while bare.frame():
    bare.box(width=300, height=200, radius=16, color=bare.rgb(40, 120, 255))
bare.quit()
