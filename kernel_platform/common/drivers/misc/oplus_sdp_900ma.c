// SPDX-License-Identifier: GPL-2.0-only
/*
 * oplus_sdp_900ma.c - allow 900 mA on a plain USB data port (SDP)
 *
 * Update OPLUS V1 and V2 SDP limits before the charger modules probe.
 * Set oplus_sdp_900ma=0 at boot to keep the original device tree.
 * USB 2.0 data ports may only support 500 mA.
 */
#define pr_fmt(fmt) "sdp900ma: " fmt

#include <linux/slab.h>
#include <asm/byteorder.h>
#include <linux/fs.h>		/* struct inode, struct file */
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>	/* MODULE_LICENSE / MODULE_DESCRIPTION */
#include <linux/of.h>
#include <linux/proc_fs.h>	/* proc_create, struct proc_ops */
#include <linux/seq_file.h>	/* single_open, seq_read, seq_printf */
#include <linux/string.h>
#include <linux/types.h>

/* V1: OPLUS_CHG framework */
#define V1_PROP_SDP	"qcom,input_current_usb_ma"
#define V1_PROP_CHG	"qcom,input_current_charger_ma"
#define V1_COMPATIBLE	"qcom,battery-charger"
#define V1_SDP_MA	900		/* OPLUS_CHG_900_CHARGING_CURRENT */

/* V2: OPLUS_CHG_V2 framework, v2/oplus_chg_wired.c */
#define V2_PROP_POWER	"oplus_spec,input-power-mw"
#define V2_COMPATIBLE	"oplus,wired"
#define V2_MODE_SDP	1		/* OPLUS_WIRED_CHG_MODE_SDP */
#define V2_VBUS_5V_MV	5000		/* OPLUS_CHG_VBUS_5V */
#define V2_SDP_MW	(V1_SDP_MA * V2_VBUS_5V_MV / 1000)	/* 4500 */
#define V2_SDP_MW_FLOOR	2500		/* stock value, must be below target */

static bool oplus_sdp_900ma __ro_after_init = true;

static int __init oplus_sdp_900ma_setup(char *str)
{
	oplus_sdp_900ma = !(str && str[0] == '0');
	return 1;
}
__setup("oplus_sdp_900ma=", oplus_sdp_900ma_setup);

/* Each matching node needs its own persistent property and value. */
static int __init replace_prop(struct device_node *np, const char *name,
			       const void *value, size_t len)
{
	struct property *prop;
	int ret;

	prop = kzalloc(sizeof(*prop) + len, GFP_KERNEL);
	if (!prop)
		return -ENOMEM;

	prop->name = (char *)name;
	prop->length = len;
	prop->value = memcpy(prop + 1, value, len);
	ret = of_update_property(np, prop);
	if (ret)
		kfree(prop);
	return ret;
}

/* ------------------------------------------------------------------------
 * V1: qcom,input_current_usb_ma = <900>
 *
 * Walks every "qcom,battery-charger" node and updates the SDP limit on each.
 * A node is skipped when the tree already gives SDP as much as a real charger
 * (nothing to fix) or when it is already at 900 or above (idempotent).
 * ------------------------------------------------------------------------ */
static int __init fix_v1_node(struct device_node *np)
{
	__be32 v1_prop_value = cpu_to_be32(V1_SDP_MA);
	u32 usb_ma = 0, chg_ma = 0, after = 0;
	bool had;
	int rc;

	had = of_find_property(np, V1_PROP_SDP, NULL) != NULL;

	if (of_property_read_u32(np, V1_PROP_SDP, &usb_ma))
		usb_ma = 0;
	if (of_property_read_u32(np, V1_PROP_CHG, &chg_ma))
		chg_ma = 0;

	if (chg_ma && usb_ma >= chg_ma) {
		pr_notice("V1 %pOF: skipped, SDP limit %u >= charger limit %u mA\n",
			  np, usb_ma, chg_ma);
		return 0;
	}
	if (usb_ma >= V1_SDP_MA) {
		pr_notice("V1 %pOF: skipped, already %u mA\n", np, usb_ma);
		return 0;
	}

	rc = replace_prop(np, V1_PROP_SDP, &v1_prop_value,
			  sizeof(v1_prop_value));
	if (rc) {
		pr_err("V1 %pOF: FAILED to set %s, of_update_property rc=%d\n",
		       np, V1_PROP_SDP, rc);
		return rc;
	}

	rc = of_property_read_u32(np, V1_PROP_SDP, &after);
	if (rc || after != V1_SDP_MA) {
		pr_err("V1 %pOF: FAILED readback, got %u (rc=%d), wanted %u\n",
		       np, after, rc, V1_SDP_MA);
		return -EIO;
	}

	if (had)
		pr_warn("V1 %pOF: %s %u -> %u mA%s\n", np, V1_PROP_SDP,
			usb_ma, after,
			chg_ma ? "" : " (no charger limit on this node)");
	else
		pr_warn("V1 %pOF: %s was absent, added as %u mA\n", np,
			V1_PROP_SDP, after);

	return 1;
}

static int __init fix_v1(void)
{
	struct device_node *np;
	int nodes = 0, changed = 0;

	for_each_compatible_node(np, NULL, V1_COMPATIBLE) {
		nodes++;
		if (fix_v1_node(np) > 0)
			changed++;
	}

	if (nodes) {
		pr_notice("V1: %d node(s) with \"%s\", %d updated\n",
			  nodes, V1_COMPATIBLE, changed);
		return changed;
	}

	/*
	 * Some trees carry the limits on a node without that compatible string
	 * (a sub-node, or an older layout).  Fall back to the property walk so
	 * a tree this driver has not seen still gets fixed.
	 */
	for_each_node_with_property(np, V1_PROP_SDP) {
		nodes++;
		if (fix_v1_node(np) > 0)
			changed++;
	}

	if (nodes) {
		pr_warn("V1: %d node(s) found by property only (no \"%s\"), %d updated\n",
			nodes, V1_COMPATIBLE, changed);
		return changed;
	}

	pr_info("V1: no \"%s\" node and no %s property (framework not present?)\n",
		V1_COMPATIBLE, V1_PROP_SDP);
	return -ENODEV;
}

/* ------------------------------------------------------------------------
 * V2: oplus_spec,input-power-mw[SDP] = 4500 mW
 *
 * A flat array indexed by OPLUS_WIRED_CHG_MODE_*, so only entry [1] changes.
 * Index 0 (UNKNOWN) and every real charger mode keep their budget.  The array
 * is copied whole, so a device tree that supplies fewer than 9 entries - this
 * platform supplies 7 - keeps its length and its remaining entries.
 * ------------------------------------------------------------------------ */
#define V2_MAX_WORDS	32
#ifndef V2_MODES
#define V2_MODES	9		/* OPLUS_WIRED_CHG_MODE_MAX */
#endif

static int __init fix_v2_node(struct device_node *np)
{
	__be32 v2_prop_value[V2_MAX_WORDS];
	struct property *pp;
	u32 after = 0;
	int words, rc;

	pp = of_find_property(np, V2_PROP_POWER, NULL);
	if (pp) {
		if (!pp->value || pp->length <= 0 || pp->length % sizeof(u32))
			return -EINVAL;
		words = pp->length / sizeof(u32);
		if (words <= V2_MODE_SDP) {
			pr_err("V2 %pOF: %s has only %d entries, no SDP slot - skipped\n",
			       np, V2_PROP_POWER, words);
			return 0;
		}
		if (words > V2_MAX_WORDS) {
			pr_err("V2 %pOF: %s has %d entries (max %d) - skipped\n",
			       np, V2_PROP_POWER, words, V2_MAX_WORDS);
			return 0;
		}

		/* keep the length the overlay gave it; touch only the SDP slot */
		memcpy(v2_prop_value, pp->value, pp->length);
		if (v2_prop_value[V2_MODE_SDP] != cpu_to_be32(V2_SDP_MW_FLOOR)) {
			pr_notice("V2 %pOF: skipped, %s[%d] is already %u mW\n",
				  np, V2_PROP_POWER, V2_MODE_SDP,
				  be32_to_cpu(v2_prop_value[V2_MODE_SDP]));
			return 0;
		}

		v2_prop_value[V2_MODE_SDP] = cpu_to_be32(V2_SDP_MW);
		rc = replace_prop(np, V2_PROP_POWER, v2_prop_value,
				  pp->length);
	} else {
		/*
		 * Absent.  Publish the whole table, not just the first two
		 * entries: a short property would be accepted at parse time
		 * and then replaced wholesale by default_config.
		 */
		static const u32 full_default[V2_MODES] = {
			V2_SDP_MW_FLOOR, V2_SDP_MW, 7500, 10000, 18000, 18000,
			18000, 36000, 36000
		};

		for (words = 0; words < V2_MODES; words++)
			v2_prop_value[words] = cpu_to_be32(full_default[words]);

		rc = replace_prop(np, V2_PROP_POWER, v2_prop_value,
				  V2_MODES * sizeof(u32));
	}

	if (rc) {
		pr_err("V2 %pOF: FAILED to set %s, of_update_property rc=%d\n",
		       np, V2_PROP_POWER, rc);
		return rc;
	}

	if (of_property_read_u32_index(np, V2_PROP_POWER, V2_MODE_SDP, &after)) {
		pr_err("V2 %pOF: FAILED readback of %s[%d]\n",
		       np, V2_PROP_POWER, V2_MODE_SDP);
		return -EIO;
	}

	pr_warn("V2 %pOF: %s[%d] %u -> %u mW, i.e. %u mA at %d mV\n", np,
		V2_PROP_POWER, V2_MODE_SDP, V2_SDP_MW_FLOOR, after,
		after * 1000 / V2_VBUS_5V_MV, V2_VBUS_5V_MV);

	return 1;
}

static int __init fix_v2(void)
{
	struct device_node *np;
	int nodes = 0, changed = 0;

	for_each_compatible_node(np, NULL, V2_COMPATIBLE) {
		nodes++;
		if (fix_v2_node(np) > 0)
			changed++;
	}

	if (nodes) {
		pr_notice("V2: %d node(s) with \"%s\", %d updated\n",
			  nodes, V2_COMPATIBLE, changed);
		return changed;
	}

	for_each_node_with_property(np, V2_PROP_POWER) {
		nodes++;
		if (fix_v2_node(np) > 0)
			changed++;
	}

	if (nodes) {
		pr_warn("V2: %d node(s) found by property only (no \"%s\"), %d updated\n",
			nodes, V2_COMPATIBLE, changed);
		return changed;
	}

	pr_info("V2: no \"%s\" node and no %s property (framework not present?)\n",
		V2_COMPATIBLE, V2_PROP_POWER);
	return -ENODEV;
}

/* ------------------------------------------------------------------------
 * /proc/sdp900ma - what the patch did, readable long after dmesg scrolled
 *
 * The early initcall runs before userspace, so its dmesg lines can be gone by
 * the time you get a shell.  This file re-reads the same properties and prints
 * the current value, which also makes regressions obvious: if it says 500 you
 * know the edit did not survive, without needing the boot log at all.
 * ------------------------------------------------------------------------ */
/*
 * Not __init for the same reason: called from sdp900ma_show().
 *     section mismatch in reference: sdp900ma_show (.text) ->
 *         find_first_u32_prop (.init.text)
 */
static struct device_node *find_first_u32_prop(const char *compat,
					       const char *prop)
{
	struct device_node *np;

	for_each_compatible_node(np, NULL, compat)
		if (of_find_property(np, prop, NULL))
			return np;

	return of_find_node_with_property(NULL, prop);
}

static int sdp900ma_show(struct seq_file *m, void *v)
{
	struct device_node *np;
	u32 usb = 0, chg = 0, mw = 0;
	int have_v1 = 0, have_v2 = 0;

	np = find_first_u32_prop(V1_COMPATIBLE, V1_PROP_SDP);
	if (np && !of_property_read_u32(np, V1_PROP_SDP, &usb)) {
		have_v1 = 1;
		of_property_read_u32(np, V1_PROP_CHG, &chg);
		seq_printf(m, "V1 %pOF: %s = %u mA", np, V1_PROP_SDP, usb);
		if (usb >= V1_SDP_MA)
			seq_puts(m, "  [OK]\n");
		else
			seq_printf(m, "  [NOT APPLIED, want %d]\n",
				   V1_SDP_MA);
		if (chg)
			seq_printf(m, "V1 %pOF: %s = %u mA (unchanged)\n",
				   np, V1_PROP_CHG, chg);
	}
	of_node_put(np);

	np = find_first_u32_prop(V2_COMPATIBLE, V2_PROP_POWER);
	if (np && !of_property_read_u32_index(np, V2_PROP_POWER, V2_MODE_SDP,
					      &mw)) {
		have_v2 = 1;
		seq_printf(m, "V2 %pOF: %s[%d] = %u mW = %u mA at %d mV",
			   np, V2_PROP_POWER, V2_MODE_SDP, mw,
			   mw * 1000 / V2_VBUS_5V_MV, V2_VBUS_5V_MV);
		if (mw >= V2_SDP_MW)
			seq_puts(m, "  [OK]\n");
		else
			seq_printf(m, "  [NOT APPLIED, want %d mW]\n",
				   V2_SDP_MW);
	}
	of_node_put(np);

	if (!have_v1 && !have_v2)
		seq_puts(m, "no OPLUS charger node found\n");

	seq_printf(m, "enabled=%d target=%d mA\n",
		   oplus_sdp_900ma ? 1 : 0, V1_SDP_MA);

	return 0;
}

static int sdp900ma_open(struct inode *inode, struct file *file)
{
	return single_open(file, sdp900ma_show, NULL);
}

static const struct proc_ops sdp900ma_proc_ops = {
	.proc_open	= sdp900ma_open,
	.proc_read	= seq_read,
	.proc_lseek	= seq_lseek,
	.proc_release	= single_release,
};

static int __init sdp900ma_proc_init(void)
{
	if (!proc_create("sdp900ma", 0444, NULL, &sdp900ma_proc_ops))
		pr_warn("could not create /proc/sdp900ma (procfs?)\n");

	return 0;
}
/* after /proc exists; the property edit itself stays at early_initcall */
late_initcall(sdp900ma_proc_init);

static int __init oplus_sdp_900ma_init(void)
{
	int rc1, rc2;

	pr_warn("init: %s, SDP target %d mA\n",
		oplus_sdp_900ma ? "enabled" : "disabled by oplus_sdp_900ma=0",
		V1_SDP_MA);

	if (!oplus_sdp_900ma)
		return 0;

	rc1 = fix_v1();
	rc2 = fix_v2();

	/*
	 * A device only needs one of the two frameworks, so "V2 not present"
	 * on a V1 device is not a failure.  It is a failure only when neither
	 * was found, which means this tree does not have an OPLUS charger node
	 * at all - then nothing can work and that must be loud.
	 */
	if (rc1 == -ENODEV && rc2 == -ENODEV)
		pr_err("neither charger node found - nothing was changed\n");
	else
		pr_warn("done: V1 %s, V2 %s\n",
			rc1 > 0 ? "updated" : (rc1 == 0 ? "nothing to do" : "absent"),
			rc2 > 0 ? "updated" : (rc2 == 0 ? "nothing to do" : "absent"));

	return 0;
}

early_initcall(oplus_sdp_900ma_init);

MODULE_DESCRIPTION("Allow 900 mA input current on SDP (OPLUS V1 and V2 charger)");
MODULE_LICENSE("GPL v2");
