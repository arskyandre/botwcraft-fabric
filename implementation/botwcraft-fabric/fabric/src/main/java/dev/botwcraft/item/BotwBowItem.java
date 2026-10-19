package dev.botwcraft.item;

import net.minecraft.world.entity.LivingEntity;
import net.minecraft.world.entity.projectile.Projectile;
import net.minecraft.world.entity.projectile.arrow.AbstractArrow;
import net.minecraft.world.item.BowItem;
import net.minecraft.world.item.ItemStack;
import net.minecraft.world.level.Level;

/**
 * BOTW bridge (report 88, step 13): one of the game's bows (botwcraft:botw_bow; which one: botwcraft:botw_name). It
 * draws and shoots as Minecraft's bow does, with the game's arrows too (BotwArrows); its arrows hit harder the stronger
 * the game's bow (the Traveler's Bow, 5, as Minecraft's own).
 */
public class BotwBowItem extends BowItem {
	public BotwBowItem(Properties properties) {
		super(properties);
	}

	@Override
	protected Projectile createProjectile(Level level, LivingEntity shooter, ItemStack weapon, ItemStack ammo, boolean critical) {
		Projectile projectile = super.createProjectile(level, shooter, weapon, ammo, critical);
		BotwItemInfo.Info info = BotwItemInfo.of(weapon.get(BotwItems.BOTW_NAME));
		if (projectile instanceof AbstractArrow arrow && info != null && info.attack() > 0) {
			arrow.setBaseDamage(2.0 * (25.0 + info.attack()) / 30.0);
		}
		return projectile;
	}
}
